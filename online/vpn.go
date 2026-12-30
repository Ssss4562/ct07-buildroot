// Import only VLESS links. Untrusted files cannot supply commands or arbitrary sing-box settings.
package main

import (
	"context"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"github.com/makiuchi-d/gozxing"
	"github.com/makiuchi-d/gozxing/qrcode"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"regexp"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unicode"
)

const base = "/ct07-system/ct07-online/"
const bin = base + "sing-box"
const profile = base + "profile"

type M = map[string]any

func readLink(name string, limit int64) string {
	fd, e := syscall.Open(name, syscall.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
	if e != nil {
		return ""
	}
	f := os.NewFile(uintptr(fd), "input")
	defer f.Close()
	st, e := f.Stat()
	if e != nil || !st.Mode().IsRegular() || st.Size() > limit {
		return ""
	}
	b, e := io.ReadAll(io.LimitReader(f, limit+1))
	if e != nil || int64(len(b)) > limit {
		return ""
	}
	return strings.TrimSpace(string(b))
}

var uuidPattern = regexp.MustCompile("^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$")

func parse(s string) M {
	if len(s) > 8192 || strings.ContainsAny(s, "\n\r\x00") {
		return nil
	}
	u, e := url.Parse(s)
	if e != nil || u.Scheme != "vless" || u.User == nil || u.Hostname() == "" {
		return nil
	}
	uuid := u.User.Username()
	port, e := strconv.Atoi(u.Port())
	if e != nil || port < 1 || port > 65535 || !uuidPattern.MatchString(uuid) {
		return nil
	}
	q := u.Query()
	if q.Get("allowInsecure") == "1" || (q.Get("encryption") != "" && q.Get("encryption") != "none") {
		return nil
	}
	out := M{"type": "vless", "tag": "proxy", "server": u.Hostname(), "server_port": port, "uuid": uuid}
	if flow := q.Get("flow"); flow != "" {
		if flow != "xtls-rprx-vision" {
			return nil
		}
		out["flow"] = flow
	}
	sni := q.Get("sni")
	if sni == "" {
		sni = u.Hostname()
	}
	tls := M{"enabled": true, "server_name": sni}
	if fp := q.Get("fp"); fp != "" {
		tls["utls"] = M{"enabled": true, "fingerprint": fp}
	}
	switch q.Get("security") {
	case "reality":
		pub, e := base64.RawURLEncoding.DecodeString(q.Get("pbk"))
		if e != nil || len(pub) != 32 || q.Get("sni") == "" {
			return nil
		}
		tls["reality"] = M{"enabled": true, "public_key": q.Get("pbk"), "short_id": q.Get("sid")}
		if tls["utls"] == nil {
			tls["utls"] = M{"enabled": true, "fingerprint": "chrome"}
		}
	case "tls":
	default:
		return nil
	}
	out["tls"] = tls
	switch q.Get("type") {
	case "", "tcp", "raw":
		if q.Get("headerType") != "" && q.Get("headerType") != "none" {
			return nil
		}
	case "ws":
		t := M{"type": "ws", "path": q.Get("path")}
		if h := q.Get("host"); h != "" {
			t["headers"] = M{"Host": h}
		}
		out["transport"] = t
	case "grpc":
		out["transport"] = M{"type": "grpc", "service_name": q.Get("serviceName")}
	default:
		return nil
	}
	return out
}

const maxBody = 1 << 20

type library struct {
	Source   string
	Links    []string
	Selected int
}

func load(s string) library {
	if parse(s) != nil {
		return library{Links: []string{s}}
	}
	_, body, _ := strings.Cut(s, "\n\n")
	var l library
	if json.Unmarshal([]byte(body), &l) != nil || len(l.Links) > 32 || l.Selected < 0 || l.Selected >= len(l.Links) {
		return library{}
	}
	return l
}
func (l library) encode() []byte {
	var head strings.Builder
	fmt.Fprintf(&head, "CT07 %d %d %t\n", len(l.Links), l.Selected, l.Source != "")
	for _, s := range l.Links {
		u, _ := url.Parse(s)
		name := strings.TrimSpace(u.Fragment)
		if name == "" {
			name = u.Hostname()
		}
		name = strings.Map(func(r rune) rune {
			if !unicode.IsPrint(r) {
				return -1
			}
			return r
		}, name)
		fmt.Fprintf(&head, "%.42s\n", name)
	}
	b, _ := json.Marshal(l)
	return append([]byte(head.String()+"\n"), b...)
}
func (l library) save() bool {
	f, e := os.CreateTemp(base, ".profile-*")
	if e != nil {
		return false
	}
	defer os.Remove(f.Name())
	_, e = f.Write(l.encode())
	ok := e == nil && f.Sync() == nil
	return f.Close() == nil && ok && os.Rename(f.Name(), profile) == nil
}
func links(s string) []string {
	s = strings.TrimSpace(strings.TrimPrefix(s, "\ufeff"))
	if !strings.Contains(s, "://") {
		for _, enc := range []*base64.Encoding{base64.StdEncoding, base64.RawStdEncoding, base64.URLEncoding, base64.RawURLEncoding} {
			if b, err := enc.DecodeString(s); err == nil {
				s = string(b)
				break
			}
		}
	}
	var result []string
	for _, line := range strings.Split(s, "\n") {
		line = strings.TrimSpace(line)
		if strings.HasPrefix(line, "vless://") && parse(line) != nil {
			result = append(result, line)
			if len(result) == 32 {
				break
			}
		}
	}
	return result
}
func httpsURL(s string) bool {
	u, e := url.Parse(s)
	return len(s) <= 8192 && e == nil && u.Scheme == "https" && u.Hostname() != "" && u.User == nil
}
func publicIP(ip net.IP) bool { return ip.IsGlobalUnicast() && !ip.IsPrivate() && !ip.IsLoopback() }
func download(s string) (string, error) {
	denied := errors.New("invalid subscription")
	if !httpsURL(s) {
		return "", denied
	}
	tr := &http.Transport{DialContext: func(ctx context.Context, network, addr string) (net.Conn, error) {
		host, port, e := net.SplitHostPort(addr)
		if e != nil {
			return nil, denied
		}
		ips, e := net.DefaultResolver.LookupIPAddr(ctx, host)
		if e != nil {
			return nil, e
		}
		d := net.Dialer{Timeout: 5 * time.Second}
		for _, ip := range ips {
			if !publicIP(ip.IP) {
				continue
			}
			c, e := d.DialContext(ctx, network, net.JoinHostPort(ip.IP.String(), port))
			if e == nil {
				return c, nil
			}
		}
		return nil, denied
	}}
	defer tr.CloseIdleConnections()
	client := http.Client{Transport: tr, Timeout: 20 * time.Second, CheckRedirect: func(r *http.Request, via []*http.Request) error {
		if len(via) > 4 || !httpsURL(r.URL.String()) {
			return denied
		}
		return nil
	}}
	req, e := http.NewRequest(http.MethodGet, s, nil)
	if e != nil {
		return "", e
	}
	req.Header.Set("User-Agent", "CT07/1.0")
	req.Header.Set("Accept", "text/plain, */*")
	res, e := client.Do(req)
	if e != nil {
		return "", e
	}
	defer res.Body.Close()
	b, e := io.ReadAll(io.LimitReader(res.Body, maxBody+1))
	if e != nil || len(b) > maxBody || res.StatusCode != 200 {
		return "", denied
	}
	return string(b), nil
}

// Read only the Y plane of the unrotated camera frame. No JPEG or gallery file.
func scan(r io.Reader) string {
	b := make([]byte, 640*480)
	if _, e := io.ReadFull(r, b); e != nil {
		return ""
	}
	y, e := gozxing.NewPlanarYUVLuminanceSource(b, 640, 480, 0, 0, 640, 480, false)
	if e != nil {
		return ""
	}
	bmp, e := gozxing.NewBinaryBitmap(gozxing.NewHybridBinarizer(y))
	if e != nil {
		return ""
	}
	code, e := qrcode.NewQRCodeReader().Decode(bmp, map[gozxing.DecodeHintType]any{gozxing.DecodeHintType_TRY_HARDER: true})
	if e != nil {
		return ""
	}
	s := strings.TrimSpace(code.GetText())
	if !httpsURL(s) && parse(s) == nil {
		return ""
	}
	return s
}
func main() {
	syscall.Umask(0077)
	if len(os.Args) != 2 {
		os.Exit(1)
	}
	action := os.Args[1]
	if action == "qr" {
		s := scan(os.Stdin)
		if s == "" {
			os.Exit(9)
		}
		fmt.Print(s)
		return
	}
	test := action == "--test"
	imp := !test && action != "run"
	l := load(readLink(profile, 2<<20))
	var s string
	switch {
	case test:
		s = "vless://11111111-2222-3333-4444-555555555555@192.0.2.1:443?security=tls&sni=example.org&type=tcp"
	case action == "run" || strings.HasPrefix(action, "pick:"):
		if action != "run" {
			i, e := strconv.Atoi(strings.TrimPrefix(action, "pick:"))
			if e != nil || i < 0 || i >= len(l.Links) {
				os.Exit(2)
			}
			l.Selected = i
		}
		if len(l.Links) == 0 {
			os.Exit(2)
		}
		s = l.Links[l.Selected]
	default:
		var input string
		switch action {
		case "import":
			input = readLink("/run/ct07-happ.txt", maxBody)
			if input == "" {
				input = readLink("/run/internal/Downloads/Happ.txt", maxBody)
			}
		case "paste":
			{
				b, e := io.ReadAll(io.LimitReader(os.Stdin, 8193))
				if e != nil || len(b) > 8192 {
					os.Exit(2)
				}
				input = strings.TrimSpace(string(b))
			}
		case "refresh":
			input = l.Source
			if !httpsURL(input) {
				os.Exit(8)
			}
		default:
			os.Exit(1)
		}
		var next library
		if httpsURL(input) {
			next.Source = input
			var e error
			input, e = download(input)
			if e != nil {
				os.Exit(7)
			}
		}
		next.Links = links(input)
		if len(next.Links) == 0 {
			os.Exit(2)
		}
		if action == "refresh" && len(l.Links) > 0 {
			for i, v := range next.Links {
				if v == l.Links[l.Selected] {
					next.Selected = i
					break
				}
			}
		}
		l = next
		s = l.Links[l.Selected]
	}
	out := parse(s)
	if out == nil {
		os.Exit(2)
	}
	if !imp {
		host := out["server"].(string)
		if net.ParseIP(host) == nil {
			ips, e := net.LookupHost(host)
			if e != nil || len(ips) == 0 {
				os.Exit(3)
			}
			out["server"] = ips[0]
		}
	}
	tun := M{"type": "tun", "interface_name": "ct07vpn", "address": []string{"172.30.33.1/30", "fd77:703::1/126"}, "mtu": 1280, "auto_route": true, "stack": "gvisor"}
	if test {
		tun["route_address"] = []string{"192.0.2.128/32"}
	}
	conf := M{"log": M{"disabled": true}, "inbounds": []M{tun}, "outbounds": []M{out}, "route": M{"auto_detect_interface": true, "final": "proxy"}}
	b, e := json.Marshal(conf)
	if e != nil {
		os.Exit(4)
	}
	file, e := os.CreateTemp("/run", "vpn-*.json")
	if e != nil {
		os.Exit(4)
	}
	defer os.Remove(file.Name())
	if _, e = file.Write(b); e != nil {
		file.Close()
		os.Remove(file.Name())
		os.Exit(4)
	}
	file.Close()
	cmd := exec.Command(bin, "check", "-c", file.Name())
	if test {
		cmd.Stdout = os.Stdout
		cmd.Stderr = os.Stderr
	}
	if cmd.Run() != nil {
		os.Remove(file.Name())
		os.Exit(5)
	}
	if imp {
		if !l.save() {
			os.Exit(4)
		}
		return
	}
	config, err := os.Open(file.Name())
	os.Remove(file.Name())
	if err != nil || syscall.Dup3(int(config.Fd()), 0, 0) != nil {
		os.Exit(4)
	}
	if test {
		c := exec.Command(bin, "run", "-c", "/proc/self/fd/0")
		c.Stdin = config
		c.SysProcAttr = &syscall.SysProcAttr{Pdeathsig: syscall.SIGTERM}
		c.Stdout = os.Stdout
		c.Stderr = os.Stderr
		if c.Start() != nil {
			os.Exit(6)
		}
		time.Sleep(2 * time.Second)
		_, e := os.Stat("/sys/class/net/ct07vpn")
		c.Process.Signal(syscall.SIGTERM)
		c.Wait()
		fmt.Println("TUN:", e == nil)
		return
	}
	if e := syscall.Exec(bin, []string{"sing-box", "run", "-c", "/proc/self/fd/0"}, os.Environ()); e != nil {
		os.Remove(file.Name())
		os.Exit(7)
	}
}
