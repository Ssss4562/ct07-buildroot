package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unicode"

	mx "github.com/MrCatchParkington/go-max-client/maxclient"
)

const transferLimit = 16 << 20

type maxAttachment struct {
	Type         string `json:"_type"`
	FileID       json.Number
	Name         string
	Size         int64
	URL, BaseURL string
}
type download struct {
	chat    int64
	message json.Number
	item    maxAttachment
}

func fileLabel(name string) string {
	name = filepath.Base(strings.ReplaceAll(name, "\\", "/"))
	name = clean(strings.Map(func(r rune) rune {
		if unicode.IsControl(r) || strings.ContainsRune("/\\:*?\"<>|", r) {
			return '_'
		}
		return r
	}, name), 180)
	if name == "" || strings.HasPrefix(name, ".") {
		return "MAX-file.bin"
	}
	return name
}

// The UI hands off a single already-open file. No storage path is accepted over IPC.
func receiveCommand(buf []byte) (int, *os.File, error) {
	var ctl [128]byte
	n, o, flags, _, e := syscall.Recvmsg(0, buf, ctl[:], syscall.MSG_CMSG_CLOEXEC)
	if e != nil || o == 0 {
		return n, nil, e
	}
	var file *os.File
	messages, e := syscall.ParseSocketControlMessage(ctl[:o])
	if e != nil {
		return 0, nil, e
	}
	for _, m := range messages {
		rights, err := syscall.ParseUnixRights(&m)
		if err != nil {
			continue
		}
		for _, fd := range rights {
			if file == nil && flags&(syscall.MSG_CTRUNC|syscall.MSG_TRUNC) == 0 {
				file = os.NewFile(uintptr(fd), "selection")
			} else {
				syscall.Close(fd)
			}
		}
	}
	return n, file, nil
}
func safeURL(s string) bool {
	u, e := url.Parse(s)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Port() != "" && u.Port() != "443" {
		return false
	}
	host := strings.ToLower(u.Hostname())
	for _, domain := range []string{"max.ru", "oneme.ru", "okcdn.ru", "userapi.com", "vkuser.net", "ok.ru", "vk.com", "vk.ru", "mail.ru"} {
		if host == domain || strings.HasSuffix(host, "."+domain) {
			return true
		}
	}
	return false
}
func fileHTTP() *http.Client {
	return &http.Client{Timeout: 100 * time.Second, Transport: &http.Transport{
		DialContext: func(ctx context.Context, network, address string) (net.Conn, error) {
			host, port, e := net.SplitHostPort(address)
			if e != nil {
				return nil, e
			}
			ips, e := net.DefaultResolver.LookupIPAddr(ctx, host)
			if e != nil {
				return nil, e
			}
			d := net.Dialer{Timeout: 12 * time.Second}
			for _, a := range ips {
				if a.IP.IsGlobalUnicast() && !a.IP.IsPrivate() {
					conn, e := d.DialContext(ctx, network, net.JoinHostPort(a.IP.String(), port))
					if e == nil {
						return conn, nil
					}
				}
			}
			return nil, errors.New("no address")
		}}, CheckRedirect: func(req *http.Request, via []*http.Request) error {
		if len(via) > 4 || !safeURL(req.URL.String()) {
			return http.ErrUseLastResponse
		}
		return nil
	}}
}
func (a *maxClient) upload(path, name string, f *os.File) error {
	if _, ok := a.names[path]; !ok {
		return authError
	}
	id, e := strconv.ParseInt(path, 10, 64)
	if e != nil {
		return e
	}
	st, e := f.Stat()
	if e != nil || !st.Mode().IsRegular() || st.Size() == 0 || st.Size() > transferLimit {
		return errors.New("Размер файла до 16 МБ")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 120*time.Second)
	defer cancel()
	item, e := a.c.UploadFile(ctx, fileLabel(name), io.LimitReader(f, st.Size()))
	if e != nil {
		return errors.New("MAX не принял файл")
	}
	num, e := item.FileID.Int64()
	if e != nil || num == 0 {
		return errors.New("Нет ID файла")
	}
	msg := map[string]any{"text": "", "cid": time.Now().UnixMilli(), "elements": []any{}, "attaches": []any{map[string]any{"_type": "FILE", "fileId": num}}}
	packet, e := a.c.InvokeMethod(ctx, mx.OpcodeSendMessage, map[string]any{"chatId": id, "message": msg, "notify": true})
	var status struct{ Error string }
	if e != nil || packet.Cmd != 1 || json.Unmarshal(packet.Payload, &status) != nil || status.Error != "" {
		return errors.New("Проверьте доставку в чате")
	}
	return nil
}

// MAX's photo CDN can return WebP even when the URL suggests JPEG.
// Only adjust generated PHOTO names, never a user's FILE attachment.
func photoFilename(name string, data []byte) (string, error) {
	var ext string
	switch http.DetectContentType(data) {
	case "image/jpeg":
		ext = ".jpg"
	case "image/png":
		ext = ".png"
	case "image/webp":
		ext = ".webp"
	case "image/gif":
		ext = ".gif"
	case "image/bmp":
		ext = ".bmp"
	default:
		return "", errors.New("MAX: неизвестный формат фото")
	}
	return strings.TrimSuffix(name, filepath.Ext(name)) + ext, nil
}

func (a *maxClient) download(path, index string, f *os.File) (string, error) {
	i, e := strconv.Atoi(index)
	item, ok := a.files[i]
	if e != nil || !ok || strconv.FormatInt(item.chat, 10) != path {
		return "", errors.New("Выберите строку с файлом или фото")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 100*time.Second)
	defer cancel()
	d := item.item
	if d.Size > transferLimit {
		return "", errors.New("Файл больше 16 МБ")
	}
	src := d.URL
	if d.Type == "FILE" {
		id, e := d.FileID.Int64()
		mid, err := item.message.Int64()
		if e != nil || err != nil {
			return "", errors.New("Нет ID файла")
		}
		answer, e := a.c.InvokeMethod(ctx, mx.OpcodeFileDownloadURL, map[string]any{"chatId": item.chat, "messageId": mid, "fileId": id})
		var link struct{ URL string }
		if e != nil || json.Unmarshal(answer.Payload, &link) != nil {
			return "", errors.New("Нет ссылки MAX")
		}
		src = link.URL
	} else if src == "" {
		src = d.BaseURL
	}
	if !safeURL(src) {
		return "", errors.New("Нет доступной ссылки MAX")
	}
	req, e := http.NewRequestWithContext(ctx, "GET", src, nil)
	if e != nil {
		return "", offline
	}
	resp, e := fileHTTP().Do(req)
	if e != nil {
		return "", offline
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 || resp.ContentLength > transferLimit {
		return "", errors.New("Файл недоступен или больше 16 МБ")
	}
	body := bufio.NewReader(resp.Body)
	if d.Type == "PHOTO" {
		header, _ := body.Peek(512)
		d.Name, e = photoFilename(d.Name, header)
		if e != nil {
			return "", e
		}
	}
	n, e := io.Copy(f, io.LimitReader(body, transferLimit+1))
	if e != nil || n == 0 || n > transferLimit || d.Type == "FILE" && d.Size > 0 && n != d.Size || f.Sync() != nil {
		return "", errors.New("Неполная загрузка")
	}
	return fileLabel(d.Name), nil
}
func (a *maxClient) history(id int64, title string, payload []byte) (screen, error) {
	var h struct {
		Messages []struct {
			ID       json.Number
			Sender   int64
			Text     string
			Time     int64
			Attaches []maxAttachment
		}
		Error string
	}
	if json.Unmarshal(payload, &h) != nil || h.Error != "" {
		return screen{}, errors.New("MAX: не удалось прочитать чат")
	}
	out := screen{mode: "H", title: title}
	a.files = map[int]download{}
	for i := range h.Messages {
		pos := i
		if h.Messages[0].Time < h.Messages[len(h.Messages)-1].Time {
			pos = len(h.Messages) - 1 - i
		}
		m := h.Messages[pos]
		prefix := ""
		if m.Sender == a.own {
			prefix = "Я: "
		} else if n := a.contacts[m.Sender]; n != "" {
			prefix = n + ": "
		}
		start := len(out.rows)
		if m.Text != "" {
			out.rows = append(out.rows, row{label: prefix + m.Text})
		}
		for j, d := range m.Attaches {
			tag := "[Файл] "
			if d.Type == "PHOTO" {
				tag = "[Фото] "
				d.Name = fmt.Sprintf("MAX-%s-%d.jpg", m.ID, j+1)
			} else if d.Type != "FILE" {
				continue
			}
			a.files[len(out.rows)] = download{id, m.ID, d}
			out.rows = append(out.rows, row{label: tag + fileLabel(d.Name)})
		}
		if start == len(out.rows) {
			out.rows = append(out.rows, row{label: prefix + "[Вложение]"})
		}
	}
	return out, nil
}
