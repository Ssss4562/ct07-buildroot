package main

import (
	"bytes"
	"crypto/md5"
	"encoding/hex"
	"encoding/json"
	"errors"
	"image/jpeg"
	"image/png"
	"io"
	"mime/multipart"
	"net/http"
	"net/textproto"
	"net/url"
	"os"
	"strconv"
	"strings"

	"golang.org/x/net/html"
)

const attachURL = board + "?act=attach"

var attachError = errors.New("4PDA не подтвердил вложение. Ответ не отправлен")
var noReply = errors.New("Нет формы ответа с вложениями. Проверьте вход и права в теме")

// Read the full reply form for the same topic. Do not include old draft attachments.
func (a *forumClient) attachmentForm(path string) (url.Values, url.Values, error) {
	if !a.signed {
		return nil, nil, pdaLogin
	}
	u, e := url.Parse(path)
	if e != nil || path != a.topic || !forumID(u.Query().Get("showtopic")) {
		return nil, nil, noReply
	}
	id := u.Query().Get("showtopic")
	data, e := a.read(board+"?act=Post&CODE=02&t="+id, nil)
	if e != nil {
		return nil, nil, e
	}
	v, _ := pdaForm(data, false)
	if v.Get("t") != id || v.Get("topic_id") != id || v.Get("auth_key") == "" || !v.Has("file-list") ||
		strings.TrimLeft(v.Get("CODE"), "0") != "3" || v.Get("p") != "" && v.Get("p") != "0" {
		return nil, nil, noReply
	}
	doc, e := forumDocument(data)
	if e != nil {
		return nil, nil, noReply
	}
	var options struct {
		MaxSize  int
		RelID    int
		AllowExt string
		Request  struct{ URL, ParamAction string }
	}
	var file bool
	nodes(doc, func(n *html.Node) {
		if n.Data == "input" && attr(n, "type") == "file" && attr(n, "name") == "FILE_UPLOAD[]" {
			file = true
		}
		if raw := attr(n, "data-forum-attach"); raw != "" && options.Request.URL == "" {
			_ = json.Unmarshal([]byte(raw), &options)
		}
	})
	if !file || options.RelID != 0 || options.Request.URL != attachURL || options.Request.ParamAction != "code" || options.MaxSize < 1 {
		return nil, nil, noReply
	}
	fields := url.Values{"topic_id": {id}, "index": {"1"}, "relId": {"0"}, "maxSize": {strconv.Itoa(options.MaxSize)}, "allowExt": {options.AllowExt}, "forum-attach-files": {""}}
	return v, fields, nil
}

// The board uses ASCII 2, 3 and 4 for field, record and section separators.
func attachmentID(b []byte, hash, ext string, size int) (string, error) {
	section, _, _ := strings.Cut(string(b), "\x04")
	for _, record := range strings.Split(section, "\x03") {
		f := strings.Split(record, "\x02")
		if len(f) >= 6 && forumID(f[0]) && f[0] != "0" && (strings.EqualFold(f[2], ext) || ext == "jpg" && strings.EqualFold(f[2], "jpeg")) &&
			f[4] == strconv.Itoa(size) && strings.EqualFold(f[5], hash) {
			return f[0], nil
		}
	}
	return "", attachError
}
func (a *forumClient) attachRequest(path, typ string, body io.Reader) ([]byte, error) {
	req, e := http.NewRequest("POST", attachURL, body)
	if e != nil {
		return nil, attachError
	}
	req.Header.Set("Content-Type", typ)
	req.Header.Set("Origin", "https://4pda.to")
	req.Header.Set("Referer", path)
	req.Header.Set("X-Requested-With", "XMLHttpRequest")
	req.Header.Set("User-Agent", "CT07/0.3 (Linux; mobile)")
	r, e := a.client.Do(req)
	if e != nil {
		return nil, attachError
	}
	defer r.Body.Close()
	b, e := io.ReadAll(io.LimitReader(r.Body, 65537))
	if e != nil || r.StatusCode != 200 || len(b) > 65536 {
		return nil, attachError
	}
	return b, nil
}
func (a *forumClient) uploadPicture(path string, fields url.Values, data []byte, hash, name, ext string) (string, error) {
	fields.Set("code", "check")
	fields.Set("md5", hash) // required by the forum's duplicate file check
	fields.Set("size", strconv.Itoa(len(data)))
	fields.Set("name", name)
	b, e := a.attachRequest(path, "application/x-www-form-urlencoded", strings.NewReader(fields.Encode()))
	if e != nil {
		return "", e
	}
	if code, _, _ := strings.Cut(strings.Trim(string(b), "\x03\r\n "), "\x02"); code != "0" {
		return attachmentID(b, hash, ext, len(data))
	}
	fields.Del("md5")
	fields.Del("size")
	fields.Del("name")
	fields.Set("code", "upload")
	var buf bytes.Buffer
	w := multipart.NewWriter(&buf)
	for key := range fields {
		if w.WriteField(key, fields.Get(key)) != nil {
			return "", attachError
		}
	}
	h := make(textproto.MIMEHeader)
	h.Set("Content-Disposition", `form-data; name="FILE_UPLOAD[]"; filename="`+name+`"`)
	mime := "image/png"
	if ext == "jpg" {
		mime = "image/jpeg"
	}
	h.Set("Content-Type", mime)
	part, e := w.CreatePart(h)
	if e != nil {
		return "", attachError
	}
	if _, e = part.Write(data); e != nil || w.Close() != nil {
		return "", attachError
	}
	b, e = a.attachRequest(path, w.FormDataContentType(), &buf)
	if e != nil {
		return "", e
	}
	return attachmentID(b, hash, ext, len(data))
}

func (a *forumClient) sendShot(path string, file *os.File) error {
	return a.postPicture(path, "", file, true)
}

func (a *forumClient) postPicture(path, caption string, file *os.File, shot bool) error {
	if !a.signed {
		return pdaLogin
	}
	if a.topic == "" || path != a.topic {
		return noReply
	}
	if _, e := pdaText(caption); e != nil {
		return e
	}
	limit := int64(16 << 20)
	invalid := errors.New("Выберите JPG или PNG до 16 МБ")
	if shot {
		limit = (1 << 20) - 1
		invalid = errors.New("Нужен PNG-снимок экрана CT07")
	}
	data, e := io.ReadAll(io.LimitReader(file, limit+1))
	if e != nil || int64(len(data)) > limit {
		return invalid
	}
	ext, title := "png", "Фото"
	cfg, e := png.DecodeConfig(bytes.NewReader(data))
	if shot {
		title = "Скриншот CT07"
		if e != nil || cfg.Width != 240 || cfg.Height != 320 {
			return invalid
		}
		if _, e = png.Decode(bytes.NewReader(data)); e != nil {
			return invalid
		}
	} else if e != nil {
		ext = "jpg"
		if _, e = jpeg.DecodeConfig(bytes.NewReader(data)); e != nil {
			return invalid
		}
	}
	v, fields, e := a.attachmentForm(path)
	if e != nil {
		return e
	}
	if max, _ := strconv.Atoi(fields.Get("maxSize")); max < len(data) {
		return attachError
	}
	sum := md5.Sum(data)
	hash := hex.EncodeToString(sum[:])
	name := "CT07_" + hash[:10] + "." + ext
	id, e := a.uploadPicture(path, fields, data, hash, name, ext)
	if e != nil {
		return e
	}
	if strings.TrimSpace(caption) != "" {
		caption += "\n\n"
	}
	text, e := pdaText(caption + "[spoiler=" + title + "]\n[attachment=\"" + id + ":" + name + "\"]\n[/spoiler]")
	if e != nil {
		return e
	}
	v.Set("file-list", id)
	v.Set("forum-attach-files", "")
	v.Set("post", text)
	v.Set("dosubmit", "1")
	a.reply = nil
	a.topic = "" // never repeat a public POST after a lost response
	b, e := a.read(board, v)
	if e != nil || !bytes.Contains(b, []byte("post-main-")) ||
		!(bytes.Contains(b, []byte("/post/"+id+"/")) || bytes.Contains(b, []byte(`attach_id="`+id+`"`))) {
		return pdaUnknown
	}
	return nil
}
