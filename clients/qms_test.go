package main

import (
	"io"
	"net/http"
	"strings"
	"testing"
)

const qmsContacts = `<a class="list-group-item" data-member-id="12"><div class=bage>9</div><span class=text-overflow><div class=avatar-wrap><img alt=photo></div>Тест</span></a>
<form action="?act=qms&amp;action=create-thread" method="POST"></form>`
const qmsTopics = `<form id="threads-form"><a class="list-group-item" data-thread-id="34" href="?act=qms&amp;mid=12&amp;t=34"><label>Выбрать</label><div class=bage>2</div>Привет</a>
<a class="list-group-item" data-thread-id="99" href="?act=qms&amp;mid=1&amp;t=99">Wrong</a></form>`
const qmsChat = `<form method=POST id="thread-form" data-thread-id="34" action="?act=qms&amp;mid=12&amp;t=34">
<input type=hidden name=action value=send-message><input type=hidden name=mid value=12><input type=hidden name=t value=34>
<div class=date>Вчера</div>
<div class="list-group-item" data-message-id="51"><div class=time>10:05</div><div class=msg-content>Привет<br>тебе <img alt=":)"><script>bad</script></div></div>
<div class="list-group-item our-message" data-message-id="52"><div class=time>10:06</div><div class=msg-content>Спасибо</div></div>
<textarea name=message></textarea></form>`

func TestQMS(t *testing.T) {
	t.Chdir(t.TempDir())
	a := newForum()
	if _, e := a.open("qms"); e == nil {
		t.Fatal("guest")
	}
	a.signed = true
	replies, created := 0, 0
	a.client.Transport = forumTransport(func(r *http.Request) (*http.Response, error) {
		b := ""
		switch r.URL.String() {
		case qmsURL:
			b = qmsContacts
		case qmsURL + "&mid=12":
			b = qmsTopics
		case qmsURL + "&mid=12&t=34":
			b = qmsChat
		case board + "?act=qms-xhr":
			replies++
			if r.Method != "POST" || r.FormValue("message") != "Привет + мир!" || r.FormValue("action") != "send-message" || r.FormValue("mid") != "12" || r.FormValue("t") != "34" || r.FormValue("after-message") != "52" {
				t.Fatal("wrong recipient, text or cursor")
			}
			b = `<div id="xhrData">{"t_id":34}</div><div id="xhrContent"><div data-message-id="53" class="our-message">sent</div></div>`
		case qmsURL + "&action=create-thread&xhr=body&do=1":
			created++
			if r.Method != "POST" || r.FormValue("message") != "Текст" || r.FormValue("username") != "Тест" || r.FormValue("title") != "Привет" {
				t.Fatal("new chat")
			}
			b = qmsChat
		default:
			t.Fatal("unexpected URL")
		}
		return &http.Response{Body: io.NopCloser(strings.NewReader(b)), StatusCode: 200, Header: http.Header{}, Request: r}, nil
	})
	s, e := a.open("qms")
	if e != nil || len(s.rows) != 2 || s.rows[0].target != "qms/new" || s.rows[1].label != "Тест" {
		t.Fatal(s, e)
	}
	s, e = a.open(s.rows[1].target)
	if e != nil || len(s.rows) != 1 || s.rows[0].label != "Привет" {
		t.Fatal(s, e)
	}
	path := s.rows[0].target
	s, e = a.open(path)
	if e != nil || s.mode != "H" || len(s.rows) != 2 || s.title != "Тест · Привет" || !strings.Contains(s.rows[0].label, "Я · Спасибо") || !strings.Contains(s.rows[1].label, "Тест · Привет тебе :)") || !strings.Contains(s.rows[1].label, "Вчера 10:05") {
		t.Fatal(s, e)
	}
	if _, e = a.sendQMS("qms/99/34", "x"); e == nil || replies != 0 {
		t.Fatal("wrong thread")
	}
	if next, e := a.sendQMS(path, "Привет + мир!"); e != nil || next != path || replies != 1 {
		t.Fatal(next, e)
	}
	if _, e = a.sendQMS(path, "retry"); e == nil || replies != 1 {
		t.Fatal("repeated send")
	}
	a.qms.path = "qms/new"
	a.qms.user = "Тест"
	a.qms.subject = "Привет"
	if next, e := a.sendQMS("qms/new", "Текст"); e != nil || next != path || created != 1 {
		t.Fatal(next, e)
	}
	if _, e = a.open(""); e != nil || a.qms.names != nil || a.qms.path != "" {
		t.Fatal("stale chat")
	}
}
func TestQMSRejectsUnrelatedForm(t *testing.T) {
	for _, bad := range []string{
		strings.Replace(qmsChat, "?act=qms", "https://other.invalid/?act=qms", 1),
		strings.Replace(qmsChat, "name=mid value=12", "name=mid value=99", 1),
		strings.Replace(qmsChat, "send-message", "delete-message", 1),
	} {
		doc, _ := forumDocument([]byte(bad))
		var q qmsState
		if _, e := q.history(doc, "12", "34"); e == nil || q.path != "" {
			t.Fatal("unsafe form")
		}
	}
}
