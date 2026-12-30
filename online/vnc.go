// RFB 3.8, one USB or Wi-Fi client. The phone UI supplies a read-only frame and handles keys.
package main

import (
	"bytes"
	"crypto/des"
	"crypto/rand"
	"crypto/subtle"
	"encoding/binary"
	"io"
	"math/bits"
	"net"
	"os"
	"syscall"
	"time"
	"unicode/utf8"
)

var be = binary.BigEndian
var image []byte
var pass [8]byte
var auth byte

func input(c net.Conn, n int) []byte {
	b := make([]byte, n)
	if _, err := io.ReadFull(c, b); err != nil {
		panic(err)
	}
	return b
}
func output(c net.Conn, b []byte) {
	if _, err := c.Write(b); err != nil {
		panic(err)
	}
}
func encode(c net.Conn, p []byte) {
	depth := int(p[0]) / 8
	if (depth != 1 && depth != 2 && depth != 4) || p[3] != 1 {
		panic("unsupported pixel format")
	}
	data := make([]byte, 16+240*320*depth)
	be.PutUint16(data[2:], 1)
	be.PutUint16(data[8:], 240)
	be.PutUint16(data[10:], 320)
	red, green, blue := uint32(be.Uint16(p[4:])), uint32(be.Uint16(p[6:])), uint32(be.Uint16(p[8:]))
	for i := 0; i < 240*320; i++ {
		a := uint32(binary.LittleEndian.Uint16(image[i*2:]))
		v := ((a>>11)*red/31)<<p[10] | (((a>>5)&63)*green/63)<<p[11] | ((a&31)*blue/31)<<p[12]
		for j := 0; j < depth; j++ {
			k := j
			if p[2] != 0 {
				k = depth - j - 1
			}
			data[16+i*depth+k] = byte(v >> (8 * j))
		}
	}
	output(c, data)
}
func serve(c net.Conn) {
	defer c.Close()
	defer func() { recover() }()
	c.SetDeadline(time.Now().Add(15 * time.Second))
	output(c, []byte("RFB 003.008\n"))
	ver := string(input(c, 12))
	if ver != "RFB 003.008\n" && ver != "RFB 003.007\n" && ver != "RFB 003.003\n" {
		return
	}
	if ver == "RFB 003.003\n" {
		output(c, []byte{0, 0, 0, auth})
	} else {
		output(c, []byte{1, auth})
		if input(c, 1)[0] != auth {
			return
		}
	}
	if auth == 2 {
		var challenge [16]byte
		if _, err := rand.Read(challenge[:]); err != nil {
			return
		}
		output(c, challenge[:])
		cipher, err := des.NewCipher(pass[:])
		if err != nil {
			return
		}
		cipher.Encrypt(challenge[:8], challenge[:8])
		cipher.Encrypt(challenge[8:], challenge[8:])
		if subtle.ConstantTimeCompare(input(c, 16), challenge[:]) != 1 {
			output(c, []byte{0, 0, 0, 1, 0, 0, 0, 4, 'D', 'e', 'n', 'y'})
			time.Sleep(2 * time.Second)
			return
		}
	}
	if auth == 2 || ver == "RFB 003.008\n" {
		output(c, []byte{0, 0, 0, 0})
	}
	input(c, 1)
	pix := []byte{16, 16, 0, 1, 0, 31, 0, 63, 0, 31, 11, 5, 0, 0, 0, 0}
	output(c, append(append([]byte{0, 240, 1, 64}, pix...), 0, 0, 0, 4, 'C', 'T', '0', '7'))
	keysyms := map[uint32]byte{0xff51: 'L', 0xff52: 'U', 0xff53: 'R', 0xff54: 'D', 0xff0d: 'o', 0xff8d: 'o', 0xffbe: 'l', 0xffbf: 'r', 0xff08: 'r', 0xff1b: 'e', 0xffc0: 'g'}
	var last time.Time
	for {
		c.SetDeadline(time.Now().Add(100 * time.Second))
		switch input(c, 1)[0] {
		case 0:
			pix = input(c, 19)[3:]
		case 2:
			n := be.Uint16(input(c, 3)[1:])
			if n > 512 {
				return
			}
			input(c, int(n)*4)
		case 3:
			req := input(c, 9)
			time.Sleep(time.Until(last.Add(125 * time.Millisecond)))
			if req[0] == 1 {
				end := time.Now().Add(550 * time.Millisecond)
				for time.Now().Before(end) && be.Uint32(image[153600:]) == lastSeq {
					time.Sleep(40 * time.Millisecond)
				}
			}
			lastSeq = be.Uint32(image[153600:])
			encode(c, pix)
			last = time.Now()
		case 4:
			b := input(c, 7)
			if b[0] == 0 {
				continue
			}
			sym := be.Uint32(b[3:])
			k := keysyms[sym]
			if sym >= '0' && sym <= '9' || sym == '*' || sym == '#' {
				k = byte(sym)
			}
			if sym >= 0xffb0 && sym <= 0xffb9 {
				k = byte(sym - 0xffb0 + '0')
			}
			if k != 0 {
				syscall.Sendmsg(0, []byte{k}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
			}
		case 5:
			b := input(c, 5)
			x, y := be.Uint16(b[1:]), be.Uint16(b[3:])
			if x < 240 && y >= 49 && y < 289 && b[0]&1 != 0 {
				syscall.Sendmsg(0, []byte{'C', byte(x), byte(y - 49)}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
			}
		case 6:
			n := be.Uint32(input(c, 7)[3:])
			if n > 65536 {
				return
			}
			b := input(c, int(n))
			if len(b) > 0 && len(b) <= 8192 && utf8.Valid(b) && bytes.IndexByte(b, 0) < 0 {
				syscall.Sendmsg(0, append([]byte{'P'}, b...), nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
			}
		default:
			return
		}
	}
}

var lastSeq uint32

func main() {
	config := make([]byte, 10)
	n, err := syscall.Read(0, config)
	if err != nil || n < 1 || n > 9 {
		return
	}
	auth = config[0]
	if auth == 2 && n > 1 {
		for i := 1; i < n; i++ {
			pass[i-1] = bits.Reverse8(config[i])
			config[i] = 0
		}
	} else if auth != 1 {
		return
	}
	image, err = syscall.Mmap(3, 0, 153604, syscall.PROT_READ, syscall.MAP_SHARED)
	if err != nil {
		return
	}
	addr := "127.0.0.1"
	if len(os.Args) == 2 {
		ip := net.ParseIP(os.Args[1])
		if ip == nil || ip.To4() == nil || ip.IsUnspecified() || ip.IsMulticast() {
			return
		}
		addr = ip.String()
	}
	l, err := net.Listen("tcp4", net.JoinHostPort(addr, "5900"))
	if err != nil {
		return
	}
	if _, err = os.Stdin.Write([]byte{'+'}); err != nil {
		return
	}
	for {
		c, err := l.Accept()
		if err != nil {
			return
		}
		serve(c)
	}
}
