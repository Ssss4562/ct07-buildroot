package main

import (
	"bytes"
	"net"
	"strings"
	"testing"
	"time"
)

func TestICQText(t *testing.T) {
	for _, m := range []string{"Привет ☀", "Hello 😀"} {
		data, err := icqOutgoing("12345", m)
		if err != nil {
			t.Fatal(err)
		}
		incoming := join(data[:16], words(0, 0), data[16:])
		if u, s := icqIncoming(incoming); u != "12345" || s != m {
			t.Fatalf("unicode: %q %q", u, s)
		}
		for n := range incoming {
			icqIncoming(incoming[:n])
		}
	}
	if icqText([]byte{0xcf, 0xf0, 0xe8, 0xe2, 0xe5, 0xf2}, 0) != "Привет" {
		t.Fatal("cp1251")
	}
	for _, id := range []string{"", "0", "001234", "111-22", "+555", "12345678901"} {
		if validUIN(id) {
			t.Fatal(id)
		}
	}
}

func TestKICQSession(t *testing.T) {
	c := &icqClient{}
	var servers []*oscarWire
	for i := 0; i < 2; i++ {
		client, server := net.Pipe()
		client.SetDeadline(time.Now().Add(8 * time.Second))
		server.SetDeadline(time.Now().Add(8 * time.Second))
		defer client.Close()
		defer server.Close()
		servers = append(servers, &oscarWire{Conn: server}, &oscarWire{Conn: client})
	}
	calls := 0
	dial := func() (*oscarWire, error) { calls++; return servers[2*calls-1], nil }
	done := make(chan error, 1)
	go func() {
		pw := []byte("test-only")
		err := c.connect("123456", pw, dial)
		if !bytes.Equal(pw, make([]byte, len(pw))) {
			err = badFrame
		}
		done <- err
	}()
	auth, bos := servers[0], servers[2]
	check := func(w *oscarWire, f, s uint16) snac {
		t.Helper()
		p, e := w.read()
		if e != nil || p.family != f || p.sub != s {
			t.Fatalf("wanted %x/%x got %x/%x %v", f, s, p.family, p.sub, e)
		}
		return p
	}
	if ch, _, e := auth.frame(); e != nil || ch != 1 {
		t.Fatal("auth greeting")
	}
	check(auth, 0x17, 6)
	auth.send(0x17, 7, join(words(4), []byte("test")))
	req := check(auth, 0x17, 2)
	if bytes.Contains(req.body, []byte("test-only")) {
		t.Fatal("plaintext password")
	}
	auth.send(0x17, 3, join(tlv(5, []byte("example.invalid:5190")), tlv(6, []byte("test-cookie"))))
	if ch, b, e := bos.frame(); ch != 1 || e != nil || !bytes.Equal(b, join(words(0, 1), tlv(6, []byte("test-cookie")))) {
		t.Fatal("session greeting")
	}
	bos.send(1, 3, words(1, 2, 3, 4, 9, 0x13, 0x15))
	check(bos, 1, 0x17)
	bos.send(1, 0x18, nil)
	check(bos, 1, 6)
	bos.send(1, 7, words(2))
	for _, s := range [][2]uint16{{1, 8}, {4, 2}, {2, 4}, {1, 0x1e}, {0x13, 4}, {1, 2}, {1, 0xe}} {
		check(bos, s[0], s[1])
	}
	nick := tlv(0x131, []byte("Тест"))
	bos.send(0x13, 6, join([]byte{0}, words(1, 5), []byte("55555"), words(1, 1, 0, uint16(len(nick))), nick, words(0, 1)))
	check(bos, 0x13, 7)
	bos.send(3, 0xb, append([]byte{5}, []byte("55555")...))
	bos.send(1, 0xf, nil)
	if e := <-done; e != nil {
		t.Fatal(e)
	}
	list, e := c.open("")
	if e != nil || len(list.rows) != 2 || list.rows[1].label != "+ Тест" {
		t.Fatal(list, e)
	}
	if _, e = c.open("55555"); e != nil {
		t.Fatal(e)
	}
	if c.send("44444", "нет") == nil {
		t.Fatal("wrong peer")
	}
	go func() { done <- c.send("55555", "да") }()
	outbound := check(bos, 4, 6)
	if e = <-done; e != nil {
		t.Fatal(e)
	}
	bos.send(4, 7, join(outbound.body[:16], words(0, 0), outbound.body[16:]))
	until := time.Now().Add(2 * time.Second)
	for time.Now().Before(until) {
		h, _ := c.open("55555")
		if len(h.rows) == 2 && strings.Contains(h.rows[0].label, "Тест: да") && h.rows[1].label == "Я: да" {
			return
		}
		time.Sleep(5 * time.Millisecond)
	}
	t.Fatal("incoming message")
}
