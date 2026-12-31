package main

import (
	"bytes"
	"errors"
	"golang.org/x/net/html"
	"io"
	"net/http"
	"net/url"
	"strconv"
	"strings"
)

const qmsURL = board + "?act=qms"

var qmsUnknown = errors.New("QMS не подтвердил отправку. Проверьте беседу перед повтором")
var qmsUnavailable = errors.New("QMS недоступен. Проверьте вход в 4PDA")

type qmsState struct {
	names, subjects                        map[string]string
	path, mid, thread, last, user, subject string
}

func qmsID(s string) bool { return forumID(s) && len(s) <= 18 && s[0] != '0' }
func qmsChild(n *html.Node, cl string) *html.Node {
	for c := n.FirstChild; c != nil; c = c.NextSibling {
		if has(c, cl) {
			return c
		}
	}
	return nil
}
func qmsText(n *html.Node) string {
	var b strings.Builder
	var walk func(*html.Node)
	walk = func(c *html.Node) {
		if c == nil {
			return
		}
		switch c.Data {
		case "style", "script", "button", "label", "input", "form":
			if c.Type == html.ElementNode {
				return
			}
		}
		if c.Type == html.TextNode {
			b.WriteString(c.Data)
			return
		}
		if has(c, "bage") || has(c, "avatar-wrap") || has(c, "badge") {
			return
		}
		if c.Data == "br" || c.Data == "div" || c.Data == "p" {
			b.WriteByte(' ')
		}
		if c.Data == "img" {
			alt := attr(c, "alt")
			if alt == "" {
				alt = "[Изображение]"
			}
			b.WriteString(alt)
		}
		for sub := c.FirstChild; sub != nil; sub = sub.NextSibling {
			walk(sub)
		}
		if c.Data == "div" || c.Data == "p" {
			b.WriteByte(' ')
		}
	}
	walk(n)
	return clean(b.String(), 12000)
}
func qmsForm(n *html.Node, mid, thread string) bool {
	if n.Data != "form" || !strings.EqualFold(attr(n, "method"), "post") {
		return false
	}
	base, _ := url.Parse(board)
	u, e := base.Parse(attr(n, "action"))
	if e != nil || u.Scheme != "https" || u.Host != "4pda.to" || u.User != nil || u.Path != base.Path {
		return false
	}
	q := u.Query()
	if q.Get("act") != "qms" || q.Get("mid") != mid || q.Get("t") != thread {
		return false
	}
	if thread == "" {
		return q.Get("action") == "create-thread"
	}
	if attr(n, "id") != "thread-form" || attr(n, "data-thread-id") != thread {
		return false
	}
	v := url.Values{}
	nodes(n, func(c *html.Node) {
		if c.Data == "input" && attr(c, "type") == "hidden" {
			v.Set(attr(c, "name"), attr(c, "value"))
		}
		if c.Data == "textarea" && attr(c, "name") == "message" {
			v.Set("message", "")
		}
	})
	return v.Get("action") == "send-message" && v.Get("t") == thread && v.Get("mid") == mid && v.Has("message")
}

func (q *qmsState) list(doc *html.Node, mid string) (screen, error) {
	out := screen{mode: "L", title: "QMS · Контакты"}
	if q.names == nil {
		q.names = map[string]string{}
		q.subjects = map[string]string{}
	}
	seen := map[string]bool{}
	ready, newThread := false, false
	nodes(doc, func(n *html.Node) {
		if mid == "" && qmsForm(n, "", "") {
			ready = true
			newThread = true
		}
		if mid != "" && attr(n, "id") == "threads-form" {
			ready = true
		}
		if n.Data != "a" || !has(n, "list-group-item") {
			return
		}
		member, thread := attr(n, "data-member-id"), attr(n, "data-thread-id")
		key := ""
		title := ""
		if qmsID(member) {
			name := qmsText(qmsChild(n, "text-overflow"))
			if name == "" {
				name = qmsText(n)
			}
			if name == "" {
				return
			}
			q.names[member] = clean(name, 100)
			if mid != "" {
				return
			}
			title = q.names[member]
			key = "qms/" + member
		} else if mid != "" && qmsID(thread) {
			u, e := url.Parse(attr(n, "href"))
			if e != nil || u.Query().Get("act") != "qms" || u.Query().Get("mid") != mid || u.Query().Get("t") != thread {
				return
			}
			title = clean(qmsText(n), 180)
			if title == "" {
				title = "Без темы"
			}
			key = "qms/" + mid + "/" + thread
			q.subjects[key] = title
		} else {
			return
		}
		if seen[key] {
			return
		}
		seen[key] = true
		if has(n, "unread") || has(n, "new") || attr(n, "data-unread-status") == "1" || attr(n, "data-unread-count") != "" && attr(n, "data-unread-count") != "0" {
			title = "• " + title
		}
		out.rows = append(out.rows, row{title, key})
	})
	if !ready && len(out.rows) == 0 {
		return screen{}, qmsUnavailable
	}
	if mid != "" {
		out.title = "QMS · " + q.names[mid]
	}
	if newThread {
		out.rows = append([]row{{"Новая беседа", "qms/new"}}, out.rows...)
	}
	if len(out.rows) == 0 {
		return screen{}, errors.New("Нет доступных бесед")
	}
	return out, nil
}
func (q *qmsState) history(doc *html.Node, mid, t string) (screen, error) {
	path := "qms/" + mid + "/" + t
	title := strings.Trim(q.names[mid]+" · "+q.subjects[path], " ·")
	if title == "" {
		title = "QMS"
	}
	out := screen{mode: "H", title: title}
	var form *html.Node
	nodes(doc, func(n *html.Node) {
		if form == nil && qmsForm(n, mid, t) {
			form = n
		}
	})
	if form == nil {
		return screen{}, qmsUnavailable
	}
	last := int64(0)
	date := ""
	var walk func(*html.Node)
	walk = func(n *html.Node) {
		if has(n, "date") {
			date = clean(content(n), 48)
			return
		}
		if id := attr(n, "data-message-id"); qmsID(id) && has(n, "list-group-item") {
			body := qmsChild(n, "msg-content")
			if body == nil {
				return
			}
			num, _ := strconv.ParseInt(id, 10, 64)
			if num > last {
				last = num
			}
			from := q.names[mid]
			if has(n, "our-message") {
				from = "Я"
			} else if from == "" {
				from = "Собеседник"
			}
			msg := qmsText(body)
			if msg == "" {
				msg = "[Вложение]"
			}
			stamp := qmsText(qmsChild(n, "time"))
			label := from + " · " + msg
			if stamp != "" || date != "" {
				label += "   [" + strings.TrimSpace(date+" "+stamp) + "]"
			}
			out.rows = append(out.rows, row{label: label})
			return
		}
		for c := n.FirstChild; c != nil; c = c.NextSibling {
			walk(c)
		}
	}
	walk(form)
	for i, j := 0, len(out.rows)-1; i < j; i, j = i+1, j-1 {
		out.rows[i], out.rows[j] = out.rows[j], out.rows[i]
	}
	q.mid, q.thread, q.path, q.last = mid, t, path, strconv.FormatInt(last, 10)
	return out, nil
}

func (a *forumClient) openQMS(path string) (screen, error) {
	if !a.signed {
		return screen{}, pdaLogin
	}
	q := &a.qms
	if path == "qms/new" {
		if q.path != path {
			name, e := prompt("U", "Ник на 4PDA")
			if e != nil {
				return screen{}, e
			}
			name = strings.TrimSpace(name)
			if name == "" || name != clean(name, 100) {
				return screen{}, errors.New("Проверьте ник")
			}
			title, e := prompt("S", "Тема QMS")
			if e != nil {
				return screen{}, e
			}
			title = strings.TrimSpace(title)
			if title == "" || title != clean(title, 180) {
				return screen{}, errors.New("Проверьте тему")
			}
			q.user, q.subject, q.path = name, title, path
		}
		return screen{"H", "Новая QMS · " + q.user, []row{{label: "Кому: " + q.user}, {label: "Тема: " + q.subject}, {label: "1 — написать сообщение"}}}, nil
	}
	q.path = ""
	parts := strings.Split(path, "/")
	mid, t := "", ""
	if len(parts) > 3 || parts[0] != "qms" || len(parts) > 1 && !qmsID(parts[1]) || len(parts) > 2 && !qmsID(parts[2]) {
		return screen{}, qmsUnavailable
	}
	addr := qmsURL
	if len(parts) > 1 {
		mid = parts[1]
		addr += "&mid=" + mid
	}
	if len(parts) > 2 {
		t = parts[2]
		addr += "&t=" + t
	}
	b, e := a.read(addr, nil)
	if e != nil {
		return screen{}, e
	}
	doc, e := forumDocument(b)
	if e != nil {
		return screen{}, qmsUnavailable
	}
	if t == "" {
		return q.list(doc, mid)
	}
	return q.history(doc, mid, t)
}

// QMS uses the site's UTF-8 AJAX forms even on Windows-1251 forum pages.
// No message is retried on ambiguous delivery.
func (a *forumClient) sendQMS(path, msg string) (string, error) {
	q := &a.qms
	if !a.signed || q.path != path || strings.TrimSpace(msg) == "" {
		return "", qmsUnavailable
	}
	v := url.Values{"message": {msg}, "attaches": {""}}
	addr, ref := board+"?act=qms-xhr", qmsURL
	if path == "qms/new" {
		if q.user == "" || q.subject == "" {
			return "", qmsUnavailable
		}
		addr = qmsURL + "&action=create-thread&xhr=body&do=1"
		v.Set("username", q.user)
		v.Set("title", q.subject)
	} else {
		if !qmsID(q.mid) || !qmsID(q.thread) || path != "qms/"+q.mid+"/"+q.thread {
			return "", qmsUnavailable
		}
		ref += "&mid=" + q.mid + "&t=" + q.thread
		v.Set("mid", q.mid)
		v.Set("t", q.thread)
		v.Set("action", "send-message")
		v.Set("after-message", q.last)
	}
	q.path = ""
	req, e := http.NewRequest("POST", addr, strings.NewReader(v.Encode()))
	if e != nil {
		return "", qmsUnavailable
	}
	req.Header.Set("Content-Type", "application/x-www-form-urlencoded; charset=UTF-8")
	req.Header.Set("Origin", "https://4pda.to")
	req.Header.Set("Referer", ref)
	req.Header.Set("User-Agent", "CT07/0.3 (Linux; mobile)")
	req.Header.Set("X-Requested-With", "XMLHttpRequest")
	resp, e := a.client.Do(req)
	if e != nil {
		return "", qmsUnknown
	}
	defer resp.Body.Close()
	data, e := io.ReadAll(io.LimitReader(resp.Body, 4<<20))
	if e != nil || resp.StatusCode != 200 || len(data) >= 4<<20 {
		return "", qmsUnknown
	}
	if path != "qms/new" {
		if !bytes.Contains(data, []byte("xhrData")) || !bytes.Contains(data, []byte("data-message-id")) {
			return "", qmsUnknown
		}
		return path, nil
	}
	doc, e := forumDocument(data)
	if e != nil {
		return "", qmsUnknown
	}
	next := ""
	nodes(doc, func(n *html.Node) {
		if n.Data != "form" || attr(n, "id") != "thread-form" {
			return
		}
		u, e := url.Parse(attr(n, "action"))
		if e != nil {
			return
		}
		mid, t := u.Query().Get("mid"), u.Query().Get("t")
		if qmsID(mid) && qmsID(t) && qmsForm(n, mid, t) {
			next = "qms/" + mid + "/" + t
			q.names[mid] = q.user
			q.subjects[next] = q.subject
		}
	})
	if next == "" {
		return "", qmsUnknown
	}
	return next, nil
}
