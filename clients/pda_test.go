package main

import (
	"bytes"
	"image"
	"image/color"
	"image/gif"
	"io"
	"net/http"
	"os"
	"strings"
	"testing"
)

type forumTransport func(*http.Request) (*http.Response, error)

func (f forumTransport) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }

func TestForumSignInForm(t *testing.T) {
	raw := []byte(`<form method=POST id=auth><input type=hidden name=captcha-sig value=abc><img src="https://4pda.to/s/test.gif"></form><form id=reg method=POST><input type=hidden name=captcha-sig value=other></form>`)
	v, src := pdaForm(raw, true)
	if v.Get("captcha-sig") != "abc" || src != "https://4pda.to/s/test.gif" {
		t.Fatal(v, src)
	}
	var b bytes.Buffer
	img := image.NewPaletted(image.Rect(0, 0, 240, 100), color.Palette{color.Black, color.White})
	img.SetColorIndex(33, 43, 1)
	if e := gif.Encode(&b, img, nil); e != nil {
		t.Fatal(e)
	}
	s, e := captchaScreen(b.Bytes())
	if e != nil || len(s.rows) != 100 || s.mode != "G" || s.rows[43].label[33] != 'P' || s.rows[0].label[1] != 'A' {
		t.Fatal("image data")
	}
}

func TestForumActions(t *testing.T) {
	t.Chdir(t.TempDir())
	const topic = board + "?showtopic=7"
	const fixture = `<title>Example</title><div id="post-main-123"><div class=postcolor>Привет
 <a href="/forum/dl/post/1/test.bin">test.bin</a>
 <a href="https://example.invalid/forum/dl/post/bad">bad</a></div></div>
 <form method=POST><input type=hidden name=act value=Post><input type=hidden name=t value=7><input type=hidden name=auth_key value=example><textarea name=Post></textarea></form>`
	a := newForum()
	calls := 0
	a.client.Transport = forumTransport(func(r *http.Request) (*http.Response, error) {
		b := fixture
		switch r.URL.String() {
		case board:
			expected, _ := pdaText("Ответ")
			if r.Method != "POST" || r.FormValue("Post") != expected || r.FormValue("auth_key") != "example" || r.FormValue("t") != "7" {
				t.Fatal("invalid post")
			}
			calls++
		case topic:
		case "https://4pda.to/forum/dl/post/1/test.bin":
			b = "\x00\x80\xffDATA"
		default:
			t.Fatal("unexpected request")
		}
		return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(b)), Header: http.Header{}, ContentLength: int64(len(b)), Request: r}, nil
	})
	s, e := a.open(topic)
	if e != nil || s.mode != "T" || len(s.rows) != 2 || s.rows[0].label != "[Файл] test.bin" {
		t.Fatal(s, e)
	}
	if f := filterForumPage(s, "прИВЕТ"); len(f.rows) != 1 || f.rows[0].target != "" {
		t.Fatal(f)
	}
	dest, e := os.Create("test.bin")
	if e != nil {
		t.Fatal(e)
	}
	defer dest.Close()
	if _, e = a.download(s, "1", dest); e == nil {
		t.Fatal("text download")
	}
	if name, e := a.download(s, "0", dest); e != nil || name != "test.bin" {
		t.Fatal(name, e)
	}
	data, e := os.ReadFile("test.bin")
	if e != nil || string(data) != "\x00\x80\xffDATA" {
		t.Fatal("invalid binary")
	}
	if a.send(topic, "Ответ") == nil {
		t.Fatal("anonymous post")
	}
	a.signed = true
	if a.send(topic+"0", "Ответ") == nil || a.send(topic, "Ответ") != nil || a.send(topic, "Ответ") == nil || calls != 1 {
		t.Fatal("reply status")
	}
	if _, e := a.request("https://example.invalid/", nil); e == nil {
		t.Fatal("foreign host")
	}
	search, e := parseForum(board+"?act=search", []byte(`<a href="?showtopic=7">Example topic</a>`))
	if e != nil || len(search.rows) != 1 || search.rows[0].target != topic {
		t.Fatal(search, e)
	}
}

func TestBoardSkins(t *testing.T) {
	const classic = `<div class="maintitle"><p><a href="?showforum=200">Категория</a></p></div>
 <table class="ipbtable"><tr><td class="row1"><b><a href="?showforum=5">Раздел</a></b>
 <span class="forumdesc"><b><a href="?showforum=9">Вложенный раздел</a></b></span></td>
 <td class="row2"><a href="?showtopic=88">Последнее</a></td></tr></table>`
	const mobile = `<div class="board_forum_row"><div class="board_forum_name"><a href="?showforum=5">Раздел</a></div>
 <div class="board-forum-lastpost"><a href="?showtopic=88">Последнее</a></div></div>`
	for _, skin := range []string{classic, mobile} {
		s, e := parseForum(board, []byte(skin+skin))
		if e != nil || len(s.rows) != 1 || s.rows[0] != (row{"Раздел", board + "?showforum=5"}) {
			t.Fatal(s, e)
		}
	}
	const discussion = `<div class="globalmesscontent"><a href="?showtopic=342">Notice</a></div>
 <table class="ipbtable"><tr><td class="row1"><div><span><a href="?showtopic=37">X</a></span></div>
 <span class="minipagelink"><a href="?showtopic=37&amp;st=20">2</a></span>
 <span class="lastaction"><a href="?showtopic=45">Last post</a></span></td></tr></table>`
	s, e := parseForum(board+"?showforum=7", []byte(classic+discussion))
	if e != nil || len(s.rows) != 2 || s.rows[0].label != "Раздел" || s.rows[1].label != "X" {
		t.Fatal(s, e)
	}
}

func TestSignedForumSearch(t *testing.T) {
	const search = board + "?act=search&query=ctyon"
	const page = `<form method="post"><input name="auth_key" value="private">
 <div class="maintitle"><a href="?showtopic=15">Прочие телефоны</a></div>
 <div class="postcolor-emoticons"><a href="?showtopic=600">ctyon in comment</a></div>
 <div class="maintitle"><a href="?showtopic=16">CTYON CT07</a></div>
 <div class="maintitle"><a href="?showtopic=16">CTYON CT07</a></div>
 <span class="pagelink"><a href="?act=search&amp;query=ctyon&amp;st=20">2</a></span></form>`
	s, e := parseForum(search, []byte(page))
	if e != nil || len(s.rows) != 3 || s.rows[0].target != board+"?showtopic=16" || s.rows[1].target != board+"?showtopic=15" || s.rows[2].label != "Стр. 2" {
		t.Fatal(s, e)
	}
	s, e = parseForum(s.rows[0].target, []byte(`<form><div class="postcolor-emoticons">Привет</div><textarea name="Post">скрыто</textarea></form>`))
	if e != nil || len(s.rows) != 1 || s.rows[0].label != "Привет" {
		t.Fatal(s, e)
	}
}

func TestForumMessageHits(t *testing.T) {
	html := []byte(`<div class="maintitle"><a href="?showtopic=7">CT07</a></div>
 <span class="normalname"><a href="?showuser=8">Alice</a></span>
 <div id="post-main-10"><div class="postcolor">First ctyon <a href="?showtopic=8">link</a></div>footer</div>
 <div class="maintitle"><a href="?showtopic=7">CT07</a></div>
 <span class="normalname"><a href="?showuser=9">Bob</a></span>
 <div class="postcolor" id="post-11">Second ctyon</div>
 <span class="pagelink"><a href="?act=search&amp;st=20">2</a></span>
 <span class="pagelink"><a href="?act=search&amp;st=20">2</a></span>`)
	results, e := parsePostResults(board+"?act=search", "ctyon", html)
	if e != nil || len(results.list.rows) != 3 || results.list.mode != "D" || !strings.HasPrefix(results.list.rows[2].target, "posts:") || strings.Contains(results.list.rows[0].label, "footer") {
		t.Fatal(results, e)
	}
	a := forumClient{posts: results}
	detail, e := a.open(results.list.rows[1].target)
	if e != nil || detail.mode != "J" || !strings.Contains(detail.rows[0].label, "Bob") || detail.rows[1].label != "Second ctyon" {
		t.Fatal(detail, e)
	}
	topic, e := parseForum(detail.rows[0].target, html)
	if e != nil || topic.rows[0].label != "Second ctyon" {
		t.Fatal(topic, e)
	}
	if _, e := a.open("hit:-1"); e == nil {
		t.Fatal("negative index")
	}
}
