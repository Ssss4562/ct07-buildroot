package main

import (
	"bytes"
	"encoding/base64"
	"net"
	"testing"

	"github.com/makiuchi-d/gozxing"
	"github.com/makiuchi-d/gozxing/qrcode"
)

const example = "vless://11111111-2222-3333-4444-555555555555@192.0.2.1:443?security=tls&type=ws&path=%2Fv#One"

func TestSubscription(t *testing.T) {
	body := "vmess://ignored\r\n" + example + "\r\n" + example + "2\r\n"
	for _, s := range []string{body, base64.StdEncoding.EncodeToString([]byte(body)), base64.RawURLEncoding.EncodeToString([]byte(body))} {
		l := library{Source: "https://example.org/sub", Links: links(s), Selected: 1}
		if len(l.Links) != 2 {
			t.Fatal("links")
		}
		r := load(string(l.encode()))
		if r.Selected != 1 || r.Source != l.Source || len(r.Links) != 2 || r.Links[1] != example+"2" {
			t.Fatal("saved selection")
		}
	}
	if len(load(example).Links) != 1 || len(links("https://example.org/")) != 0 || len(links("vless://bad")) != 0 {
		t.Fatal("format")
	}
	if httpsURL("http://example.org/") || httpsURL("https://private@example.org/") || publicIP(net.ParseIP("127.0.0.1")) || publicIP(net.ParseIP("192.168.1.1")) {
		t.Fatal("private address")
	}
}
func TestQR(t *testing.T) {
	for _, s := range []string{"https://example.org/sub", example, "file:///example"} {
		code, e := qrcode.NewQRCodeWriter().EncodeWithoutHint(s, gozxing.BarcodeFormat_QR_CODE, 320, 320)
		if e != nil {
			t.Fatal(e)
		}
		b := bytes.Repeat([]byte{235}, 640*480)
		for x := 0; x < 320; x++ {
			for y := 0; y < 320; y++ {
				if code.Get(x, y) {
					b[(80+x)*640+480-y] = 16
				}
			}
		}
		want := s
		if s == "file:///example" {
			want = ""
		}
		if scan(bytes.NewReader(b)) != want {
			t.Fatal("rotated QR")
		}
	}
}
