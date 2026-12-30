// CT07 internal Chromium controller. Only inherited pipes, no listening port.
package main

import (
	"bufio"
	"bytes"
	_ "embed"
	"encoding/base64"
	"encoding/binary"
	"encoding/json"
	"image/png"
	"io"
	"net/url"
	"os"
	"strings"
	"syscall"
	"time"
)

//go:embed webapps.js
var appPage string

type obj = map[string]any

var id int
var out = os.NewFile(3, "cdp-out")
var in = os.NewFile(4, "cdp-in")
var session, current string
var pixels = make([]byte, 240*240*2)

func failure(code byte) {
	syscall.Sendmsg(0, []byte{'!', code}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
}
func call(method string, params obj) int {
	id++
	packet := obj{"id": id, "method": method, "params": params}
	if session != "" {
		packet["sessionId"] = session
	}
	b, _ := json.Marshal(packet)
	if _, err := out.Write(append(b, 0)); err != nil {
		failure(3)
		os.Exit(3)
	}
	return id
}
func readProtocol(ch chan obj) {
	defer close(ch)
	r := bufio.NewReaderSize(in, 65536)
	var b []byte
	for {
		part, err := r.ReadSlice(0)
		b = append(b, part...)
		if len(b) > 8<<20 {
			return
		}
		if err == bufio.ErrBufferFull {
			continue
		}
		if err != nil {
			return
		}
		var msg obj
		if json.Unmarshal(b[:len(b)-1], &msg) == nil {
			ch <- msg
		}
		b = b[:0]
	}
}
func keys(ch chan string) {
	defer close(ch)
	b := make([]byte, 2048)
	for {
		n, err := syscall.Read(0, b)
		if err == syscall.EINTR {
			continue
		}
		if err != nil || n <= 0 {
			return
		}
		ch <- string(b[:n])
	}
}
func text(o obj, key string) string { s, _ := o[key].(string); return s }
func child(o obj, key string) obj   { m, _ := o[key].(obj); return m }
func frame(data string) {
	if len(data) > 1200000 {
		return
	}
	reader := base64.NewDecoder(base64.StdEncoding, strings.NewReader(data))
	raw, err := io.ReadAll(reader)
	if err != nil {
		return
	}
	conf, err := png.DecodeConfig(bytes.NewReader(raw))
	if err != nil || conf.Width != 240 || conf.Height != 240 {
		return
	}
	img, err := png.Decode(bytes.NewReader(raw))
	if err != nil {
		return
	}
	for y := 0; y < 240; y++ {
		for x := 0; x < 240; x++ {
			r, g, b, _ := img.At(x, y).RGBA()
			binary.LittleEndian.PutUint16(pixels[(y*240+x)*2:], uint16((r&0xf800)|((g>>5)&0x7e0)|(b>>11)))
		}
	}
	packet := make([]byte, 115200+1024)
	copy(packet, pixels)
	copy(packet[115200:], current)
	syscall.Sendmsg(0, packet, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
}
func nav(s string) {
	parsed, err := url.Parse(s)
	if err == nil && (parsed.Scheme == "https" || parsed.Scheme == "http") && parsed.Host != "" && parsed.User == nil {
		current = s
		call("Page.navigate", obj{"url": s})
	}
}
func key(s string) {
	for _, event := range []string{"keyDown", "keyUp"} {
		code := 13
		if s == "Backspace" {
			code = 8
		}
		params := obj{"type": event, "key": s, "code": s, "windowsVirtualKeyCode": code, "nativeVirtualKeyCode": code}
		if code == 13 && event == "keyDown" {
			params["text"] = "\r"
		}
		call("Input.dispatchKeyEvent", params)
	}
}

// Keep the compositor at the LCD resolution. Scale CSS pixels, including hit testing.
var widths = []int{240, 200, 160, 300}
var zoom int

func metrics() {
	w := widths[zoom]
	call("Emulation.setDeviceMetricsOverride", obj{"width": w, "height": w, "deviceScaleFactor": 240.0 / float64(w), "mobile": false, "screenWidth": w, "screenHeight": w})
}

const mobilePage = `
addEventListener('click',e=>{const a=e.target.closest?.('a[target]');if(a && a.target=='_blank') a.target='_self'},true);
addEventListener('DOMContentLoaded',()=>{
 const css=document.createElement('style');
 css.textContent='@media(max-width:320px){html,body,main,article{min-width:0!important;overflow-wrap:anywhere} body{margin-inline:4px!important} p,li,blockquote{line-height:1.36!important} img,video,iframe,table,pre,input,textarea,select{max-width:100%!important;box-sizing:border-box}img,video{height:auto!important}pre{white-space:pre-wrap!important}main,article{padding-inline:3px!important}}';
 document.head?.append(css)
},{once:true})`

func mouse(k string, x, y, dy int) {
	p := obj{"x": float64(x*widths[zoom]) / 240, "y": float64(y*widths[zoom]) / 240, "type": k}
	if k == "mouseWheel" {
		p["deltaX"] = 0
		p["deltaY"] = dy
	}
	if k == "mousePressed" || k == "mouseReleased" {
		p["button"] = "left"
		p["clickCount"] = 1
	}
	call("Input.dispatchMouseEvent", p)
}
func main() {
	input := make(chan string, 4)
	go keys(input)
	start := <-input
	webapp := strings.HasPrefix(start, "W")
	if !webapp && !strings.HasPrefix(start, "N") {
		failure(4)
		return
	}
	reply := make(chan obj, 8)
	go readProtocol(reply)
	list := call("Target.getTargets", obj{})
	attach, shot, history := -1, -1, -1
	clock := time.NewTicker(220 * time.Millisecond)
	defer clock.Stop()
	deadline := time.Now().Add(19 * time.Second)
	next := time.Now()
	var sent, pending time.Time
	waiting := webapp
	navigate := func(addr string) {
		if webapp {
			pending = time.Now()
			waiting = true
			shot = -1
		}
		nav(addr)
	}
	var retries int
	active := time.Now().Add(5 * time.Second)
	for {
		select {
		case msg, ok := <-reply:
			if !ok {
				failure(5)
				return
			}
			f, _ := msg["id"].(float64)
			r := child(msg, "result")
			switch int(f) {
			case list:
				targets, _ := r["targetInfos"].([]any)
				for _, v := range targets {
					t, _ := v.(obj)
					if text(t, "type") == "page" {
						attach = call("Target.attachToTarget", obj{"targetId": text(t, "targetId"), "flatten": true})
						break
					}
				}
				if attach < 0 {
					time.Sleep(100 * time.Millisecond)
					list = call("Target.getTargets", obj{})
				}
			case attach:
				session = text(r, "sessionId")
				if session == "" {
					attach = -1
					time.Sleep(120 * time.Millisecond)
					list = call("Target.getTargets", obj{})
					continue
				}
				call("Page.enable", obj{})
				metrics()
				call("Network.setUserAgentOverride", obj{"acceptLanguage": "ru-RU,ru,en", "userAgent": "Mozilla/5.0 (Linux; Android 12; CT07) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0 Mobile Safari/537.36"})
				call("Page.addScriptToEvaluateOnNewDocument", obj{"source": mobilePage})
				if webapp {
					call("Page.addScriptToEvaluateOnNewDocument", obj{"source": appPage})
				}
				navigate(start[1:])
				next = time.Now().Add(1300 * time.Millisecond)
			case shot:
				shot = -1
				retries = 0
				if data := text(r, "data"); data != "" {
					frame(data)
				}
			case history:
				i, _ := r["currentIndex"].(float64)
				a, _ := r["entries"].([]any)
				if int(i) > 0 && int(i) <= len(a) {
					old, _ := a[int(i)-1].(obj)
					if text(old, "url") != "about:blank" {
						call("Page.navigateToHistoryEntry", obj{"entryId": old["id"]})
						continue
					}
				}
				syscall.Sendmsg(0, []byte{'B'}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL)
			}
			switch text(msg, "method") {
			case "Page.frameNavigated":
				page := child(child(msg, "params"), "frame")
				if text(page, "parentId") == "" && strings.HasPrefix(text(page, "url"), "http") {
					current = text(page, "url")
					if text(page, "unreachableUrl") == "" {
						waiting = false
					}
				}
			case "Page.loadEventFired", "Page.domContentEventFired":
				next = time.Now()
				active = next.Add(3 * time.Second)
			case "Inspector.targetCrashed":
				failure(6)
				return
			}
		case cmd, ok := <-input:
			if !ok || cmd == "Q" {
				if !ok {
					failure(9)
				}
				return
			}
			if len(cmd) == 0 || session == "" {
				continue
			}
			active = time.Now().Add(2200 * time.Millisecond)
			next = time.Now()
			switch cmd[0] {
			case 'J', 'K':
				mod := 0
				if cmd[0] == 'K' {
					mod = 8
				}
				for _, event := range []string{"rawKeyDown", "keyUp"} {
					call("Input.dispatchKeyEvent", obj{"type": event, "key": "Tab", "code": "Tab", "windowsVirtualKeyCode": 9, "nativeVirtualKeyCode": 9, "modifiers": mod})
				}
			case 'F':
				call("Runtime.evaluate", obj{"expression": `(()=>{
                    const fields=document.querySelectorAll('textarea,input:not([type=hidden]):not([type=submit]):not([type=button]):not([type=checkbox]):not([type=radio]),[contenteditable=true]');
                    const f=Array.from(fields).find(e=>!e.disabled && !e.readOnly && e.getClientRects().length);
                    if(f){f.focus(); f.scrollIntoView({block:'center'})}
                })()`})
			case 'Z':
				zoom = (zoom + 1) % len(widths)
				metrics()
			case 'N':
				navigate(cmd[1:])
			case 'T':
				call("Input.insertText", obj{"text": cmd[1:]})
			case 'B':
				history = call("Page.getNavigationHistory", obj{})
			case 'R':
				call("Page.reload", obj{})
			case 'E':
				key("Enter")
			case 'D':
				key("Backspace")
			case 'C', 'M':
				if len(cmd) == 3 {
					x, y := int(cmd[1]), int(cmd[2])
					mouse("mouseMoved", x, y, 0)
					if cmd[0] == 'C' {
						mouse("mousePressed", x, y, 0)
						mouse("mouseReleased", x, y, 0)
					}
				}
			case 'U':
				mouse("mouseWheel", 120, 120, -widths[zoom]*3/4)
			case 'V':
				mouse("mouseWheel", 120, 120, widths[zoom]*3/4)
			}
		case t := <-clock.C:
			if session == "" {
				if t.After(deadline) {
					failure(7)
					return
				}
				continue
			}
			if waiting {
				if !pending.IsZero() && t.Sub(pending) > 15*time.Second {
					if syscall.Sendmsg(0, []byte{'?'}, nil, nil, syscall.MSG_DONTWAIT|syscall.MSG_NOSIGNAL) == nil {
						pending = time.Time{}
					}
				}
				continue
			}
			if shot >= 0 && t.Sub(sent) > 3200*time.Millisecond {
				retries++
				if retries > 4 {
					failure(8)
					return
				}
				shot = -1
			}
			if shot < 0 && !t.Before(next) {
				sent = t
				shot = call("Page.captureScreenshot", obj{"format": "png", "fromSurface": true, "optimizeForSpeed": true})
				next = t.Add(1500 * time.Millisecond)
				if t.Before(active) {
					next = t.Add(230 * time.Millisecond)
				}
			}
		}
	}
}
