package main

import (
	"encoding/json"
	"golang.org/x/text/encoding/charmap"
	"testing"
)

func TestReaders(t *testing.T) {
	html, _ := charmap.Windows1251.NewEncoder().Bytes([]byte(`<meta charset="windows-1251"><div class="board_forum_name"><a href="?showforum=5">Клуб</a><a href="https://other.example/?showforum=4">Bad</a></div>`))
	s, e := parseForum(board, html)
	if e != nil || len(s.rows) != 1 || s.rows[0].label != "Клуб" || s.rows[0].target != board+"?showforum=5" {
		t.Fatal(s, e)
	}
	s, e = parseForum(board+"?showtopic=1", []byte(`<div class="postcolor">Ответ <script>secret()</script> один</div>`))
	if e != nil || s.mode != "R" || s.rows[0].label != "Ответ один" {
		t.Fatal(s, e)
	}
	s, e = parseMusic([]byte(`{"result":{"tracks":{"results":[{"title":"Demo","artists":[{"name":"Artist"}]}]}}}`), "Поиск")
	if e != nil || s.mode != "M" || s.rows[0].label != "Artist - Demo" {
		t.Fatal(s, e)
	}
	if _, e = readURL("https://4pda.to.evil.invalid"); e == nil {
		t.Fatal("domain")
	}
}
func TestMessages(t *testing.T) {
	c := maxClient{}
	s, e := c.dialogs(json.RawMessage(`{"profile":{"contact":{"id":42}},"chats":[{"id":-12345678901234567,"title":"Test"}]}`))
	if e != nil || len(s.rows) != 1 || s.rows[0].target != "-12345678901234567" || c.own != 42 {
		t.Fatal(s, e)
	}
	if c.send("unknown", "demo") == nil {
		t.Fatal("missing chat")
	}
	if clean("one\n\rtwo\x00", 12) != "one two" {
		t.Fatal("packet delimiter")
	}
}

func TestWave(t *testing.T) {
	s, e := parseMusic([]byte(`{"result":{"sequence":[{"track":{"title":"Demo","id":"1234","artists":[{"name":"Artist"}]}}]}}`), "Моя волна")
	if e != nil || len(s.rows) != 1 || s.rows[0].target != "track:1234" {
		t.Fatal(s, e)
	}
	if _, e := musicAPI("/account/status", ""); e == nil {
		t.Fatal("missing credentials")
	}
	if _, e := musicAPI("/invalid", "example"); e == nil {
		t.Fatal("unexpected endpoint")
	}
	if _, e := qrScreen("Y", "test", "https://music.yandex.ru/track/1234"); e != nil {
		t.Fatal(e)
	}
}

func TestNamesAndFiles(t *testing.T) {
	var c maxClient
	data := []byte(`{"profile":{"contact":{"id":19}},"contacts":[{"id":11,"names":[{"name":"Display","type":"ONEME"},{"firstName":"Local","lastName":"Name","type":"LOCAL"}]}],"chats":[{"id":24,"type":"DIALOG","participants":{"11":1,"19":1}},{"id":-999,"title":"Group"}]}`)
	s, e := c.dialogs(data)
	if e != nil || s.rows[0].label != "Local Name" || s.rows[1].label != "Group" {
		t.Fatal(s, e)
	}
	s, e = c.history(24, "Local Name", []byte(`{"messages":[{"id":12345678912345678,"sender":11,"text":"test","attaches":[{"_type":"FILE","fileId":9901,"name":"../../Example.txt","size":1},{"_type":"PHOTO","baseUrl":"https://example.invalid"}]}]}`))
	if e != nil || len(s.rows) != 3 || s.rows[1].label != "[Файл] Example.txt" || c.files[1].message.String() != "12345678912345678" || c.files[2].item.Type != "PHOTO" {
		t.Fatal(s, e)
	}
	if _, e = c.download("999", "1", nil); e == nil {
		t.Fatal("wrong chat")
	}
	if _, e = c.download("24", "0", nil); e == nil {
		t.Fatal("plain text")
	}
	if safeURL("http://example.org") || safeURL("https://max.ru.example.org/") || safeURL("https://127.0.0.1/") || !safeURL("https://cdn.max.ru/path") {
		t.Fatal("file host")
	}
	if fileLabel("/tmp/../.secret") != "MAX-file.bin" {
		t.Fatal("hidden file")
	}
}
func TestVerification(t *testing.T) {
	if _, e := verificationURL("https://vk.com.example.org/", "http://127.0.0.1:2345"); e == nil {
		t.Fatal("host rejected")
	}
	u, e := verificationURL("https://id.vk.ru/check", "http://127.0.0.1:2345")
	if e != nil || u.Query().Get("origin") != "http://127.0.0.1:2345" {
		t.Fatal(u, e)
	}
}

func TestBackToMAX(t *testing.T) {
	var c maxClient
	s, err := c.dialogs([]byte(`{"profile":{"contact":{"id":10}},"contacts":[{"id":12,"names":[{"name":"Profile"},{"name":"Address Book","type":"CUSTOM"}]}],"chats":[{"id":6,"type":"DIALOG","participants":{"10":0,"12":0}},{"id":"-9007199254740993","title":"Group","participants":[]},{"id":false},{"id":-12,"title":"News","lastMessage":{"text":{}}}]}`))
	if err != nil || len(s.rows) != 3 || s.rows[0].label != "Address Book" || s.rows[1].target != "-9007199254740993" {
		t.Fatal(s, err)
	}
	if _, err = c.history(6, s.rows[0].label, []byte(`{"messages":[]}`)); err != nil {
		t.Fatal(err)
	}
	for _, bad := range []string{`{"error":"duplicate.login"}`, `{"chats":null}`, `{"chats":[{}]}`} {
		if _, err = c.dialogs([]byte(bad)); err == nil {
			t.Fatal("bad response accepted")
		}
		back, err := c.open("")
		if err != nil || len(back.rows) != 3 || back.rows[0] != s.rows[0] || back.rows[1] != s.rows[1] {
			t.Fatal(back, err)
		}
	}
	s, err = c.dialogs([]byte(`{"chats":[{"type":"DIALOG","id":6}]}`))
	if err != nil || c.own != 10 || s.rows[0].label != "Address Book" {
		t.Fatal(s, err)
	}
	s, err = c.dialogs([]byte(`{"chats":[]}`))
	if err != nil || s.mode != "L" || len(s.rows) != 0 {
		t.Fatal(s, err)
	}
}

func TestMaxPhotoNames(t *testing.T) {
	for header, ext := range map[string]string{"RIFF\xf0\x33\x00\x00WEBPVP8 ": ".webp", "\xff\xd8\xff": ".jpg", "\x89PNG\r\n\x1a\n": ".png", "GIF89a": ".gif"} {
		if name, err := photoFilename("MAX-37-1.jpg", []byte(header)); err != nil || name != "MAX-37-1"+ext {
			t.Fatal(name, err)
		}
	}
	if _, err := photoFilename("MAX-37-1.jpg", []byte("<html>error</html>")); err == nil {
		t.Fatal("non-image")
	}
}
