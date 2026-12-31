package main

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"errors"
	"net"
	"net/http"
	"net/url"
	"os"
	"strings"
	"time"
)

// Account sessions remain on the handset. Only app identifiers may be supplied
// by the distributor. Provisioned device settings override the build defaults.
func appConfig(path, fallback string) string {
	b, err := os.ReadFile(path)
	if os.IsNotExist(err) {
		return fallback
	}
	return strings.TrimSpace(string(b))
}

const loginHost = "127.0.0.1:47327"
const loginCallback = "http://" + loginHost + "/callback"

func authorizeURL(id, user, state, verifier string) string {
	digest := sha256.Sum256([]byte(verifier))
	query := url.Values{
		"response_type": {"code"}, "client_id": {id}, "redirect_uri": {loginCallback},
		"login_hint": {user}, "state": {state}, "code_challenge_method": {"S256"},
		"code_challenge": {base64.RawURLEncoding.EncodeToString(digest[:])},
	}
	return "https://oauth.yandex.ru/authorize?" + query.Encode()
}

func loginHandler(id, user, state, verifier string, done chan<- string) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("X-Frame-Options", "DENY")
		if r.Method != "GET" || r.Host != loginHost {
			http.NotFound(w, r)
			return
		}
		if r.URL.Path == "/start/"+state {
			http.Redirect(w, r, authorizeURL(id, user, state, verifier), http.StatusFound)
			return
		}
		q := r.URL.Query()
		if r.URL.Path != "/callback" || q.Get("state") != state || len(q["state"]) != 1 || (q.Get("error") == "" && (q.Get("code") == "" || len(q["code"]) != 1)) {
			http.NotFound(w, r)
			return
		}
		code := q.Get("code")
		if q.Get("error") != "" {
			code = ""
		}
		w.Header().Set("Content-Type", "text/plain; charset=utf-8")
		w.Write([]byte("Возврат в Яндекс Музыку…"))
		select {
		case done <- code:
		default:
		}
	}
}

func yandexLogin() (string, error) {
	fields := strings.Fields(appConfig("ya.app", buildYandex))
	if len(fields) < 1 || len(fields) > 2 {
		return "", errors.New("В этой сборке не настроен вход через Яндекс ID. Нужна регистрация приложения CT07.")
	}
	username, err := prompt("U", "Логин Яндекса или почта")
	if err != nil {
		return "", err
	}
	username = strings.TrimSpace(username)
	if len(username) == 0 || len(username) > 254 || strings.ContainsAny(username, " \t\r\n") {
		return "", errors.New("Проверьте логин")
	}
	l, err := net.Listen("tcp4", loginHost)
	if err != nil {
		return "", errors.New("Не удалось открыть окно Яндекс ID")
	}
	defer l.Close()
	var nonce [56]byte
	if _, err = rand.Read(nonce[:]); err != nil {
		return "", authError
	}
	state := base64.RawURLEncoding.EncodeToString(nonce[:24])
	verifier := base64.RawURLEncoding.EncodeToString(nonce[24:])
	done := make(chan string, 1)
	server := &http.Server{Handler: loginHandler(fields[0], username, state, verifier, done), ReadTimeout: 5 * time.Second, WriteTimeout: 5 * time.Second, MaxHeaderBytes: 8192}
	defer server.Close()
	go server.Serve(l)
	emit(screen{mode: "B", title: "http://" + loginHost + "/start/" + state})
	select {
	case code := <-done:
		if code == "" {
			return "", errors.New("Яндекс ID не подтвердил вход")
		}
		reply, e := oauth("token", url.Values{"grant_type": {"authorization_code"}, "code": {code}, "client_id": {fields[0]}, "code_verifier": {verifier}})
		if e != nil {
			return "", e
		}
		if reply.Error != "" || reply.Token == "" {
			return "", errors.New("Яндекс ID не выдал доступ приложению")
		}
		return reply.Token, nil
	case <-time.After(5 * time.Minute):
		return "", errors.New("Время входа истекло")
	}
}
