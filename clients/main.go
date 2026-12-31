// Native CT07 clients. The UI owns a private SOCK_SEQPACKET on fd 0.
// Targets and chat IDs stay in the worker. The UI only sends row indices.
package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"runtime/debug"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unicode"
	"unicode/utf8"

	qr "github.com/skip2/go-qrcode"
)

type row struct{ label, target string }
type screen struct {
	mode, title string
	rows        []row
}
type backend interface {
	open(string) (screen, error)
	send(string, string) error
}
type reader struct{ load func(string) (screen, error) }

func (r reader) open(x string) (screen, error) { return r.load(x) }
func (reader) send(string, string) error       { return errors.New("Только чтение") }
func clean(s string, n int) string {
	s = strings.Map(func(r rune) rune {
		if unicode.IsControl(r) || unicode.Is(unicode.Cf, r) {
			return ' '
		}
		return r
	}, s)
	s = strings.Join(strings.Fields(s), " ")
	if len(s) > n {
		s = s[:n-3]
		for !utf8.ValidString(s) {
			s = s[:len(s)-1]
		}
		s += "…"
	}
	return s
}
func emit(s screen) {
	var b strings.Builder
	b.WriteString(s.mode + clean(s.title, 190))
	for _, r := range s.rows {
		line := clean(r.label, 14000)
		if b.Len()+len(line) > 55000 || strings.Count(b.String(), "\n") >= 160 {
			break
		}
		if line == "" {
			line = "(пусто)"
		}
		b.WriteByte('\n')
		b.WriteString(line)
	}
	if _, err := syscall.Write(0, []byte(b.String())); err != nil {
		os.Exit(0)
	}
}
func qrCode(title, link string) error {
	s, e := qrScreen("Q", title, link)
	if e == nil {
		emit(s)
	}
	return e
}
func qrScreen(mode, title, link string) (screen, error) {
	if link == "" {
		return screen{}, errors.New("QR недоступен")
	}
	q, e := qr.New(link, qr.Medium)
	if e != nil {
		return screen{}, e
	}
	s := screen{mode: mode, title: title}
	for _, line := range q.Bitmap() {
		var b strings.Builder
		for _, v := range line {
			if v {
				b.WriteByte('1')
			} else {
				b.WriteByte('0')
			}
		}
		s.rows = append(s.rows, row{label: b.String()})
	}
	if len(s.rows) > 105 {
		return screen{}, errors.New("Слишком большой QR")
	}
	return s, nil
}
func readURL(addr string) ([]byte, error) {
	u, e := url.Parse(addr)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Host != "4pda.to" && u.Host != "api.music.yandex.net" {
		return nil, errors.New("Адрес недоступен")
	}
	c := http.Client{Timeout: 18 * time.Second, CheckRedirect: func(r *http.Request, via []*http.Request) error {
		if len(via) > 4 || r.URL.Host != u.Host || r.URL.Scheme != "https" {
			return http.ErrUseLastResponse
		}
		return nil
	}}
	req, e := http.NewRequestWithContext(context.Background(), "GET", addr, nil)
	if e != nil {
		return nil, e
	}
	req.Header.Set("User-Agent", "CT07/0.3 (Linux; mobile)")
	resp, e := c.Do(req)
	if e != nil {
		return nil, errors.New("Проверьте сеть и время")
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 {
		return nil, fmt.Errorf("Ошибка сайта %d", resp.StatusCode)
	}
	b, e := io.ReadAll(io.LimitReader(resp.Body, 4<<20))
	if e != nil || len(b) == 4<<20 {
		return nil, errors.New("Ошибка чтения")
	}
	return b, nil
}
func main() {
	if len(os.Args) != 2 {
		return
	}
	debug.SetMemoryLimit(52 << 20)
	syscall.Umask(0077)
	var app backend
	switch os.Args[1] {
	case "4pda":
		app = newForum()
	case "music":
		app = reader{music}
	case "telegram":
		app = &telegramClient{}
	case "icq":
		app = &icqClient{notify: func() {
			// One packet tells the shell to refresh when it is safe to move the list.
			_ = syscall.Sendmsg(0, []byte{'!'}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
		}}
	case "max":
		app = &maxClient{}
	default:
		return
	}
	var stack []string
	path := ""
	var page screen
	var buf [2048]byte
	for {
		s, e := app.open(path)
		if e != nil {
			s = screen{"E", "Ошибка", []row{{label: e.Error()}}}
		}
		if (path == "phone" || path == "qr" || path == "token" || path == "login" || path == "yaqr" || path == "device" || path == "forget") && e == nil {
			stack = nil
			path = ""
		}
		if c, ok := app.(*icqClient); ok && path == "new" && s.mode == "H" {
			path = c.peer
		}
		page = s
		filtered := false
		emit(page)
		for {
			n, file, err := receiveCommand(buf[:])
			if err == syscall.EINTR {
				continue
			}
			if err != nil || n <= 0 {
				return
			}
			cmd, arg := buf[0], string(buf[1:n])
			if file != nil {
				m, ok := app.(*maxClient)
				var status error
				name := ""
				if p, isForum := app.(*forumClient); isForum && page.mode == "T" && (cmd == 'p' || cmd == 'a') {
					if cmd == 'a' {
						status = p.postPicture(path, arg, file, false)
					} else {
						status = p.sendShot(path, file)
					}
					if status == nil {
						emit(screen{mode: "K", title: "4PDA"})
					}
				} else if isForum && page.mode == "T" && cmd == 'd' {
					name, status = p.download(page, arg, file)
				} else if !ok || page.mode != "H" {
					status = errors.New("Выберите чат MAX")
				} else if cmd == 'd' {
					name, status = m.download(path, arg, file)
				} else if cmd == 'u' {
					status = m.upload(path, arg, file)
				} else {
					status = errors.New("Ошибка выбора файла")
				}
				file.Close()
				if status != nil && cmd == 'a' && page.mode == "T" && status != pdaUnknown {
					// No public POST was made. Keep the editor and its attachment available.
					emit(screen{mode: "!", title: status.Error()})
					continue
				}
				if status != nil {
					emit(screen{"E", "Вложения", []row{{label: status.Error()}}})
					continue
				}
				if cmd == 'd' {
					emit(screen{mode: "K", title: name})
					emit(page)
					continue
				}
				break
			}
			if _, forum := app.(*forumClient); forum && cmd == 'f' && path != "" && page.mode != "E" {
				term, err := prompt("S", "Найти на странице")
				if err == nil {
					page = filterForumPage(s, term)
					filtered = true
				}
				emit(page)
				continue
			}
			if cmd == 'b' {
				if filtered {
					page = s
					filtered = false
					emit(page)
					continue
				}
				if len(stack) == 0 {
					emit(screen{mode: "X"})
					return
				}
				path = stack[len(stack)-1]
				stack = stack[:len(stack)-1]
			} else if cmd == 'r' {
				if p, ok := app.(*forumClient); ok && page.mode == "D" {
					p.posts = nil
				}
				if m, ok := app.(*maxClient); ok && path == "" && page.mode == "L" && m.c != nil {
					page, e = m.refresh()
					if e != nil {
						page = screen{"E", "MAX", []row{{label: e.Error()}}}
					}
					emit(page)
					continue
				}
			} else if cmd == 's' && page.mode == "T" && strings.TrimSpace(arg) != "" {
				if p, ok := app.(*forumClient); ok {
					if err := p.send(path, arg); err != nil {
						emit(screen{"E", "4PDA", []row{{label: err.Error()}}})
						continue
					}
				}
			} else if cmd == 's' && page.mode == "H" && strings.TrimSpace(arg) != "" {
				if p, ok := app.(*forumClient); ok {
					next, err := p.sendQMS(path, arg)
					if err != nil {
						emit(screen{"E", "QMS", []row{{label: err.Error()}}})
						continue
					}
					path = next
				} else if app.send(path, arg) != nil {
					emit(screen{"E", "Статус неизвестен", []row{{label: "Проверьте чат перед повторной отправкой."}}})
					continue
				}
			} else {
				target := ""
				if cmd == 'o' {
					i, e := strconv.Atoi(arg)
					if e == nil && i >= 0 && i < len(page.rows) {
						target = page.rows[i].target
					}
				}
				if cmd == 'q' && page.mode == "M" && strings.TrimSpace(arg) != "" {
					target = "search:" + arg
				}
				if target == "" {
					emit(page)
					continue
				}
				if len(stack) == 20 {
					stack = stack[1:]
				}
				stack = append(stack, path)
				path = target
			}
			break
		}
	}
}
