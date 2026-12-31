package main

import (
	"bytes"
	"crypto/md5" // OSCAR's legacy challenge-response requires MD5.
	"encoding/binary"
	"errors"
	"io"
	"net"
	"strings"
	"sync"
	"time"
)

// Classic KICQ has no transport encryption. Keep the destination fixed, even
// when the login server returns a numeric BOS address.
const kicqHost = "kicq.ru:5190"

var badFrame = errors.New("ICQ: неверный ответ сервера")
var lostICQ = errors.New("Соединение ICQ закрыто. Войдите заново.")
var rejectedICQ = errors.New("KICQ не подтвердил вход. Проверьте UIN и пароль.")
var be = binary.BigEndian

func words(v ...uint16) []byte {
	b := make([]byte, 0, 2*len(v))
	for _, n := range v {
		b = be.AppendUint16(b, n)
	}
	return b
}
func join(chunks ...[]byte) []byte    { return bytes.Join(chunks, nil) }
func tlv(tag uint16, b []byte) []byte { return append(words(tag, uint16(len(b))), b...) }

type cursor struct {
	b   []byte
	err bool
}

func (r *cursor) take(n int) []byte {
	if n < 0 || len(r.b) < n || r.err {
		r.err = true
		return nil
	}
	v := r.b[:n]
	r.b = r.b[n:]
	return v
}
func (r *cursor) word() uint16 {
	b := r.take(2)
	if r.err {
		return 0
	}
	return be.Uint16(b)
}
func (r *cursor) block() []byte { return r.take(int(r.word())) }
func (r *cursor) name() string {
	b := r.take(1)
	if r.err {
		return ""
	}
	return string(r.take(int(b[0])))
}
func (r *cursor) tags() map[uint16][]byte {
	m := map[uint16][]byte{}
	for !r.err && len(r.b) > 0 {
		tag := r.word()
		m[tag] = r.block()
	}
	return m
}

type oscarWire struct {
	net.Conn
	mu  sync.Mutex
	seq uint16
}
type snac struct {
	family, sub, flags uint16
	body               []byte
}

func (w *oscarWire) frame() (byte, []byte, error) {
	var h [6]byte
	if _, e := io.ReadFull(w, h[:]); e != nil {
		return 0, nil, lostICQ
	}
	if h[0] != 42 {
		return 0, nil, badFrame
	}
	b := make([]byte, int(be.Uint16(h[4:])))
	if _, e := io.ReadFull(w, b); e != nil {
		return 0, nil, lostICQ
	}
	return h[1], b, nil
}
func (w *oscarWire) read() (snac, error) {
	for {
		ch, b, e := w.frame()
		if e != nil {
			return snac{}, e
		}
		if ch == 4 {
			return snac{}, lostICQ
		}
		if ch != 2 {
			continue
		}
		r := cursor{b: b}
		s := snac{family: r.word(), sub: r.word(), flags: r.word()}
		r.take(4)
		if s.flags&0x8000 != 0 {
			r.block()
		}
		if r.err {
			return snac{}, badFrame
		}
		s.body = r.b
		return s, nil
	}
}
func (w *oscarWire) write(ch byte, b []byte) error {
	w.mu.Lock()
	defer w.mu.Unlock()
	if len(b) > 65535 {
		return badFrame
	}
	w.seq++
	if ch == 2 {
		be.PutUint32(b[6:10], uint32(w.seq))
	}
	data := join([]byte{42, ch}, words(w.seq, uint16(len(b))), b)
	w.SetWriteDeadline(time.Now().Add(8 * time.Second))
	n, e := w.Write(data)
	if e != nil || n != len(data) {
		return lostICQ
	}
	return nil
}
func (w *oscarWire) send(f, s uint16, b []byte) error {
	return w.write(2, append(words(f, s, 0, 0, 0), b...))
}
func dialICQ() (*oscarWire, error) {
	c, e := net.DialTimeout("tcp", kicqHost, 12*time.Second)
	if e != nil {
		return nil, errors.New("Нет связи с kicq.ru:5190")
	}
	c.SetReadDeadline(time.Now().Add(22 * time.Second))
	w := &oscarWire{Conn: c}
	ch, b, e := w.frame()
	if e != nil || ch != 1 || len(b) < 4 || be.Uint32(b) != 1 {
		c.Close()
		return nil, badFrame
	}
	return w, nil
}
func (w *oscarWire) authorize(uin string, password []byte) ([]byte, error) {
	if w.write(1, words(0, 1)) != nil || w.send(0x17, 6, tlv(1, []byte(uin))) != nil {
		return nil, lostICQ
	}
	ask, e := w.read()
	if e != nil {
		return nil, e
	}
	if ask.family != 0x17 || ask.sub != 7 {
		return nil, rejectedICQ
	}
	r := cursor{b: ask.body}
	key := r.block()
	if r.err || len(key) == 0 {
		return nil, badFrame
	}
	digest := md5.Sum(password)
	h := md5.New()
	h.Write(key)
	h.Write(digest[:])
	h.Write([]byte("AOL Instant Messenger (SM)"))
	clear(digest[:])
	data := join(tlv(1, []byte(uin)), tlv(0x25, h.Sum(nil)), tlv(0x4c, nil), tlv(3, []byte("CT07 ICQ")), tlv(0x16, words(0x10a)), tlv(0x17, words(1)), tlv(0x18, words(0)), tlv(0x19, words(0)), tlv(0x1a, words(1)), tlv(0xf, []byte("ru")), tlv(0xe, []byte("ru")))
	if w.send(0x17, 2, data) != nil {
		return nil, lostICQ
	}
	login, e := w.read()
	if e != nil {
		return nil, e
	}
	if login.family != 0x17 || login.sub != 3 {
		return nil, rejectedICQ
	}
	r = cursor{b: login.body}
	v := r.tags()
	if r.err || len(v[6]) == 0 || len(v[8]) > 0 {
		return nil, rejectedICQ
	}
	// Only the fixed endpoint receives the cookie; never dial a server-supplied host.
	return v[6], nil
}
func (w *oscarWire) expect(f, s uint16) ([]byte, error) {
	for i := 0; i < 32; i++ {
		p, e := w.read()
		if e != nil {
			return nil, e
		}
		if p.family == f && p.sub == s {
			return p.body, nil
		}
		if p.family == f && p.sub == 1 {
			return nil, badFrame
		}
	}
	return nil, badFrame
}
func (w *oscarWire) begin(cookie []byte) error {
	if w.write(1, join(words(0, 1), tlv(6, cookie))) != nil {
		return lostICQ
	}
	families, e := w.expect(1, 3)
	if e != nil {
		return e
	}
	var versions, ready []byte
	for _, pair := range [][2]uint16{{1, 3}, {2, 1}, {3, 1}, {4, 1}, {9, 1}, {0x13, 4}, {0x15, 1}} {
		for j := 0; j+1 < len(families); j += 2 {
			if be.Uint16(families[j:]) == pair[0] {
				versions = append(versions, words(pair[0], pair[1])...)
				ready = append(ready, words(pair[0], pair[1], 0x0110, 0x0629)...)
				break
			}
		}
	}
	if len(versions) == 0 {
		return badFrame
	}
	if e = w.send(1, 0x17, versions); e != nil {
		return e
	}
	if _, e = w.expect(1, 0x18); e != nil {
		return e
	}
	if e = w.send(1, 6, nil); e != nil {
		return e
	}
	rates, e := w.expect(1, 7)
	if e != nil {
		return e
	}
	if len(rates) < 2 {
		return badFrame
	}
	count := int(be.Uint16(rates))
	if count > 100 {
		return badFrame
	}
	var ack []byte
	for i := 1; i <= count; i++ {
		ack = append(ack, words(uint16(i))...)
	}
	for _, p := range []snac{
		{1, 8, 0, ack},
		{4, 2, 0, words(0, 0, 3, 0x1f40, 0x3e7, 0x3e7, 0, 0)},
		{2, 4, 0, tlv(5, []byte{0x09, 0x46, 0x13, 0x4e, 0x4c, 0x7f, 0x11, 0xd1, 0x82, 0x22, 0x44, 0x45, 0x53, 0x54, 0, 0})},
		{1, 0x1e, 0, tlv(6, words(0, 0))},
		{0x13, 4, 0, nil},
		{1, 2, 0, ready},
		{1, 0x0e, 0, nil},
	} {
		if e = w.send(p.family, p.sub, p.body); e != nil {
			return e
		}
	}
	return nil
}
func validUIN(s string) bool {
	return len(s) >= 3 && len(s) <= 10 && s[0] != '0' && strings.Trim(s, "0123456789") == ""
}
