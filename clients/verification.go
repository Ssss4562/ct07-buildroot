package main

import (
	"context"
	"crypto/rand"
	"encoding/json"
	"errors"
	"fmt"
	"html/template"
	"io"
	"net"
	"net/http"
	"net/url"
	"strings"
	"time"

	mx "github.com/MrCatchParkington/go-max-client/maxclient"
)

// MAX's interactive verification is rendered by the provider. The user must
// complete the widget in Chromium before the app requests a phone code.
var widget = template.Must(template.New("check").Parse(`<!doctype html>
<meta name="referrer" content="no-referrer">
<style>html,body{margin:0!important}iframe{border:none;width:360px;height:520px;transform:scale(.64);transform-origin:0 0;max-width:none!important}</style>
<iframe title="Проверка MAX" id="challenge" src="{{.Link}}"></iframe>
<script>
const widget=document.getElementById("challenge");
addEventListener("message",async e=>{
 if(e.source!==widget.contentWindow || e.origin!==new URL(widget.src).origin ||
    e.data?.type!=="vk-sak-sdk" || e.data.handler!=="VKCaptchaGetResult")return;
 const token=e.data.params?.token;
 if(typeof token==="string" && token.length>0){
   await fetch(location.pathname,{method:"POST",body:token});
 }
});
</script>`))

func verificationURL(link, origin string) (*url.URL, error) {
	u, e := url.Parse(link)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Port() != "" {
		return nil, authError
	}
	for _, domain := range []string{"vk.com", "vk.ru", "vk-captcha.ru", "vkcaptcha.ru", "max.ru", "oneme.ru"} {
		if u.Host == domain || strings.HasSuffix(u.Host, "."+domain) {
			q := u.Query()
			q.Set("origin", origin)
			q.Set("autofocus", "1")
			q.Set("variant", "block")
			u.RawQuery = q.Encode()
			return u, nil
		}
	}
	return nil, authError
}
func verifyMAX(ctx context.Context, c *mx.Client, number string) (string, error) {
	answer, e := c.InvokeMethod(ctx, 224, map[string]any{"source": "auth", "identifier": number})
	if e != nil {
		return "", offline
	}
	var result struct{ Link, Error string }
	if json.Unmarshal(answer.Payload, &result) != nil {
		return "", authError
	}
	if result.Error != "" {
		return "", maxFailure(result.Error)
	}
	if result.Link == "" {
		return "", nil
	}
	ln, e := net.Listen("tcp4", "127.0.0.1:0")
	if e != nil {
		return "", e
	}
	defer ln.Close()
	host := ln.Addr().String()
	origin := "http://" + host
	link, e := verificationURL(result.Link, origin)
	if e != nil {
		return "", errors.New("Проверка недоступна. Войдите по QR.")
	}
	var nonce [16]byte
	if _, e = rand.Read(nonce[:]); e != nil {
		return "", authError
	}
	path := fmt.Sprintf("/%x", nonce)
	done := make(chan string, 1)
	srv := http.Server{ReadTimeout: 5 * time.Second, WriteTimeout: 5 * time.Second, MaxHeaderBytes: 8192}
	srv.Handler = http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Host != host || r.URL.Path != path {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("X-Frame-Options", "DENY")
		if r.Method == "GET" {
			w.Header().Set("Content-Type", "text/html; charset=utf-8")
			widget.Execute(w, struct{ Link string }{link.String()})
			return
		}
		if r.Method != "POST" || r.Header.Get("Origin") != origin {
			w.WriteHeader(403)
			return
		}
		b, e := io.ReadAll(http.MaxBytesReader(w, r.Body, 8192))
		if e != nil || len(b) == 0 {
			w.WriteHeader(400)
			return
		}
		w.WriteHeader(204)
		select {
		case done <- string(b):
		default:
		}
	})
	go srv.Serve(ln)
	defer srv.Close()
	emit(screen{mode: "B", title: origin + path})
	select {
	case value := <-done:
		return value, nil
	case <-ctx.Done():
		return "", errors.New("Истекло время проверки. Войдите по QR.")
	}
}
func maxFailure(reason string) error {
	r := strings.ToLower(reason)
	switch {
	case strings.Contains(r, "captcha"):
		return errors.New("MAX просит проверку. Войдите по QR.")
	case strings.Contains(r, "limit") || strings.Contains(r, "frequent") || strings.Contains(r, "flood"):
		return errors.New("MAX ограничил попытки. Повторите позже.")
	case strings.Contains(r, "phone"):
		return errors.New("MAX отклонил номер. Проверьте код страны.")
	case strings.Contains(r, "code"):
		return errors.New("MAX не принял код.")
	default:
		return errors.New("MAX не подтвердил вход. Попробуйте QR.")
	}
}
