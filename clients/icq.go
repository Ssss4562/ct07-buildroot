package main

import (
	"crypto/rand"
	"encoding/binary"
	"errors"
	"sort"
	"strings"
	"sync"
	"time"
	"unicode/utf16"
	"unicode/utf8"

	"golang.org/x/text/encoding/charmap"
)

type icqBuddy struct {
	name   string
	online bool
	unread int
	lines  []row
}
type icqClient struct {
	notify  func()
	mu      sync.Mutex
	wire    *oscarWire
	buddies map[string]*icqBuddy
	peer    string
	closed  bool
}

func (a *icqClient) buddy(u string) *icqBuddy {
	if !validUIN(u) {
		return nil
	}
	if a.buddies == nil {
		a.buddies = make(map[string]*icqBuddy)
	}
	if a.buddies[u] == nil {
		if len(a.buddies) >= 1000 {
			return nil
		}
		a.buddies[u] = &icqBuddy{name: u}
	}
	return a.buddies[u]
}
func (b *icqBuddy) add(s string) {
	b.lines = append([]row{{label: clean(s, 1400)}}, b.lines...)
	if len(b.lines) > 35 {
		b.lines = b.lines[:35]
	}
}
func icqText(b []byte, charset uint16) string {
	if charset == 2 {
		var code []uint16
		for len(b) >= 2 {
			code = append(code, be.Uint16(b))
			b = b[2:]
		}
		return strings.TrimRight(string(utf16.Decode(code)), "\x00")
	}
	if !utf8.Valid(b) {
		b, _ = charmap.Windows1251.NewDecoder().Bytes(b)
	}
	return strings.TrimRight(string(b), "\x00")
}
func icqIncoming(p []byte) (string, string) {
	r := cursor{b: p}
	r.take(8)
	ch := r.word()
	u := r.name()
	r.word()
	for n := r.word(); n > 0 && !r.err; n-- {
		r.word()
		r.block()
	}
	v := r.tags()
	if r.err || !validUIN(u) {
		return "", ""
	}
	switch ch {
	case 1:
		fr := cursor{b: v[2]}
		for len(fr.b) > 0 && !fr.err {
			kind := fr.word()
			body := fr.block()
			if !fr.err && kind == 0x0101 && len(body) >= 4 {
				return u, icqText(body[4:], be.Uint16(body))
			}
		}
	case 4:
		b := v[5]
		if len(b) >= 8 && b[4] == 1 {
			n := int(binary.LittleEndian.Uint16(b[6:]))
			if n <= len(b)-8 {
				return u, icqText(b[8:8+n], 0)
			}
		}
	}
	return "", ""
}
func icqOutgoing(u, msg string) ([]byte, error) {
	if !validUIN(u) || strings.TrimSpace(msg) == "" || len(msg) > 1600 {
		return nil, errors.New("Проверьте UIN и сообщение")
	}
	cookie := make([]byte, 8)
	if _, e := rand.Read(cookie); e != nil {
		return nil, e
	}
	text := words(2, 0)
	for _, r := range utf16.Encode([]rune(msg)) {
		text = be.AppendUint16(text, r)
	}
	fragments := join(tlv(0x501, []byte{1}), tlv(0x101, text))
	return join(cookie, words(1), []byte{byte(len(u))}, []byte(u), tlv(2, fragments), tlv(6, nil)), nil
}
func (a *icqClient) update(p snac) {
	a.mu.Lock()
	defer a.mu.Unlock()
	r := cursor{b: p.body}
	switch {
	case p.family == 0x13 && p.sub == 6:
		r.take(1)
		for n := r.word(); n > 0 && !r.err; n-- {
			u := string(r.block())
			r.take(4)
			class := r.word()
			fields := cursor{b: r.block()}
			if class != 0 || r.err {
				continue
			}
			contact := a.buddy(u)
			if contact == nil {
				continue
			}
			if name := clean(icqText(fields.tags()[0x131], 0), 100); name != "" {
				contact.name = name
			}
		}
	case p.family == 3 && (p.sub == 0xb || p.sub == 0xc):
		if b := a.buddy(r.name()); b != nil {
			b.online = p.sub == 0xb
		}
	case p.family == 4 && p.sub == 7:
		u, text := icqIncoming(p.body)
		if b := a.buddy(u); b != nil && text != "" {
			b.add(b.name + ": " + text)
			b.unread++
		}
	}
}
func (a *icqClient) receive(w *oscarWire) {
	done := make(chan struct{})
	defer func() {
		close(done)
		w.Close()
		a.mu.Lock()
		if a.wire == w {
			a.closed = true
		}
		a.mu.Unlock()
		if a.notify != nil {
			a.notify()
		}
	}()
	go func() {
		ticker := time.NewTicker(60 * time.Second)
		defer ticker.Stop()
		for {
			select {
			case <-done:
				return
			case <-ticker.C:
				if w.write(5, nil) != nil {
					w.Close()
					return
				}
			}
		}
	}()
	for {
		p, e := w.read()
		if e != nil {
			return
		}
		a.update(p)
		if a.notify != nil && (p.family == 4 && p.sub == 7 || p.family == 3 && (p.sub == 0xb || p.sub == 0xc) || p.family == 0x13 && p.sub == 6 && p.flags&1 == 0) {
			a.notify()
		}
		if p.family == 0x13 && p.sub == 6 && p.flags&1 == 0 {
			if w.send(0x13, 7, nil) != nil {
				return
			}
		}
	}
}
func (a *icqClient) connect(u string, password []byte, dial func() (*oscarWire, error)) error {
	defer clear(password)
	auth, e := dial()
	if e != nil {
		return e
	}
	cookie, e := auth.authorize(u, password)
	auth.Close()
	if e != nil {
		return e
	}
	defer clear(cookie)
	w, e := dial()
	if e != nil {
		return e
	}
	if e = w.begin(cookie); e != nil {
		w.Close()
		return e
	}
	// Consume initial roster parts before presenting the list. Presence
	// notifications may be interleaved with the sign-in response.
	for i := 0; i < 4096; i++ {
		p, e := w.read()
		if e != nil {
			w.Close()
			return e
		}
		a.update(p)
		if p.family == 0x13 && p.sub == 6 && p.flags&1 == 0 {
			if e = w.send(0x13, 7, nil); e != nil {
				w.Close()
				return e
			}
		}
		if p.family == 1 && p.sub == 0xf {
			w.SetReadDeadline(time.Time{})
			a.wire = w
			go a.receive(w)
			return nil
		}
	}
	w.Close()
	return badFrame
}
func (a *icqClient) open(path string) (screen, error) {
	if a.wire == nil {
		if path == "about" {
			return screen{"E", "ICQ · KICQ", []row{{label: "Нужен UIN с kicq.ru. Соединение без шифрования. Используйте отдельный пароль. История хранится до выхода. 1 — сообщение, Функции → Обновить — новые сообщения."}}}, nil
		}
		if path != "login" {
			return screen{"L", "ICQ · kicq.ru:5190", []row{{"Войти по UIN · без TLS", "login"}, {"О подключении", "about"}}}, nil
		}
		u, e := prompt("N", "Номер ICQ (UIN)")
		if e != nil || !validUIN(u) {
			return screen{}, errors.New("Нужен цифровой UIN")
		}
		pass, e := prompt("P", "Пароль KICQ")
		if e != nil || pass == "" {
			return screen{}, authError
		}
		b, e := charmap.Windows1251.NewEncoder().Bytes([]byte(pass))
		pass = ""
		if e != nil || len(b) > 64 {
			return screen{}, errors.New("Проверьте пароль KICQ")
		}
		if e = a.connect(u, b, dialICQ); e != nil {
			return screen{}, e
		}
		path = ""
	}
	if path == "new" {
		u, e := prompt("N", "UIN собеседника")
		if e != nil || !validUIN(u) {
			return screen{}, errors.New("Проверьте UIN")
		}
		path = u
	}
	a.mu.Lock()
	defer a.mu.Unlock()
	if validUIN(path) {
		b := a.buddy(path)
		if b == nil {
			return screen{}, errors.New("Список контактов заполнен")
		}
		a.peer = path
		b.unread = 0
		title := b.name
		if title != path {
			title += " · " + path
		}
		if a.closed {
			title = "Офлайн · " + title
		}
		return screen{"H", title, append([]row(nil), b.lines...)}, nil
	}
	a.peer = ""
	out := screen{"L", "ICQ · KICQ", []row{{"Написать по UIN", "new"}}}
	if a.closed {
		out.title = "ICQ · связь потеряна"
	}
	var list []row
	for u, b := range a.buddies {
		label := "− " + b.name
		if b.online {
			label = "+ " + b.name
		}
		if b.unread > 0 {
			label = "* " + label
		}
		list = append(list, row{label, u})
	}
	sort.Slice(list, func(i, j int) bool { return list[i].label < list[j].label })
	out.rows = append(out.rows, list...)
	return out, nil
}
func (a *icqClient) send(path, msg string) error {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.closed || a.wire == nil {
		return lostICQ
	}
	if path != a.peer || a.buddies[path] == nil {
		return errors.New("Выберите собеседника")
	}
	b, e := icqOutgoing(path, msg)
	if e != nil {
		return e
	}
	if e = a.wire.send(4, 6, b); e != nil {
		return e
	}
	a.buddies[path].add("Я: " + msg)
	return nil
}
