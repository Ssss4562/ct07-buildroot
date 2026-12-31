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
