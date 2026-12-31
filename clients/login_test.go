package main

import (
	"net/http"
	"net/http/httptest"
	"net/url"
	"os"
	"testing"
)

func TestYandexLogin(t *testing.T) {
	done := make(chan string, 1)
	h := loginHandler("test-app", "test+demo@example.invalid", "nonce", "verifier", loginCallback, done)
	get := func(address string) *httptest.ResponseRecorder {
		w := httptest.NewRecorder()
		h(w, httptest.NewRequest(http.MethodGet, address, nil))
		return w
	}
	w := get("http://" + loginHost + "/start/nonce")
	u, err := url.Parse(w.Header().Get("Location"))
	if err != nil || w.Code != 302 || u.Scheme != "https" || u.Host != "oauth.yandex.ru" || u.Path != "/authorize" {
		t.Fatal("wrong auth destination")
	}
	q := u.Query()
	if q.Get("login_hint") != "test+demo@example.invalid" || q.Get("redirect_uri") != loginCallback || q.Get("state") != "nonce" || q.Get("code_challenge_method") != "S256" || len(q.Get("code_challenge")) != 43 || q.Has("code_verifier") || q.Has("client_secret") {
		t.Fatal("authorization request")
	}
	for _, addr := range []string{loginCallback + "?code=123", loginCallback + "?state=x&code=123", loginCallback + "?state=nonce&code=a&code=b", "http://example.invalid/callback?state=nonce&code=123"} {
		if get(addr).Code != 404 || len(done) != 0 {
			t.Fatal("accepted invalid callback")
		}
	}
	if get(loginCallback+"?state=nonce&code=123").Code != 200 || len(done) != 1 || <-done != "123" {
		t.Fatal("code")
	}
	if get(loginCallback+"?state=nonce&error=denied").Code != 200 || len(done) != 1 || <-done != "" {
		t.Fatal("cancellation")
	}
}
func TestRegistration(t *testing.T) {
	t.Chdir(t.TempDir())
	if appConfig("telegram.api", "default") != "default" {
		t.Fatal("fallback")
	}
	if err := os.WriteFile("telegram.api", []byte("override\n"), 0600); err != nil {
		t.Fatal(err)
	}
	if appConfig("telegram.api", "default") != "override" {
		t.Fatal("override")
	}
	s, e := music("auth")
	if e != nil || s.rows[0].target != "login" {
		t.Fatal(s, e)
	}
	if buildYandex == "" {
		if _, err := yandexLogin(false); err == nil {
			t.Fatal("unregistered login")
		}
	}
}

func TestDisplayCodeLogin(t *testing.T) {
	t.Chdir(t.TempDir())
	if err := os.WriteFile("ya.redirect", []byte(displayCallback+"\n"), 0600); err != nil {
		t.Fatal(err)
	}
	s, err := music("auth")
	if err != nil || s.rows[1].target != "yaqr" {
		t.Fatal("missing QR option")
	}
	link := authorizeURL("test-id", "", "nonce", "verifier", displayCallback)
	u, err := url.Parse(link)
	if err != nil || u.Query().Get("redirect_uri") != displayCallback || u.Query().Has("login_hint") || u.Query().Has("client_secret") {
		t.Fatal("incorrect QR request")
	}
	screen, err := qrScreen("W", "test", link)
	if err != nil || len(screen.rows) > 105 || len(screen.rows) < 20 {
		t.Fatal("QR dimensions")
	}
	done := make(chan string, 1)
	h := loginHandler("test-id", "test", "nonce", "verifier", displayCallback, done)
	w := httptest.NewRecorder()
	h(w, httptest.NewRequest("GET", loginCallback+"?state=nonce&code=1234567", nil))
	if w.Code != 404 || len(done) != 0 {
		t.Fatal("manual flow accepted loopback")
	}
}
