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

const displayCallback = "https://oauth.yandex.ru/verification_code"

func manualYandex() bool { return appConfig("ya.redirect", "") == displayCallback }

func authorizeURL(id, user, state, verifier, redirect string) string {
	digest := sha256.Sum256([]byte(verifier))
	query := url.Values{
		"response_type": {"code"}, "client_id": {id}, "redirect_uri": {redirect},
		"state": {state}, "code_challenge_method": {"S256"},
		"code_challenge": {base64.RawURLEncoding.EncodeToString(digest[:])},
	}
	if user != "" {
		query.Set("login_hint", user)
	}
	return "https://oauth.yandex.ru/authorize?" + query.Encode()
}

func loginHandler(id, user, state, verifier, redirect string, done chan<- string) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("X-Frame-Options", "DENY")
		if r.Method != "GET" || r.Host != loginHost {
			http.NotFound(w, r)
			return
		}
		if r.URL.Path == "/start/"+state {
			http.Redirect(w, r, authorizeURL(id, user, state, verifier, redirect), http.StatusFound)
			return
		}
		q := r.URL.Query()
		if redirect != loginCallback || r.URL.Path != "/callback" || q.Get("state") != state || len(q["state"]) != 1 || (q.Get("error") == "" && (q.Get("code") == "" || len(q["code"]) != 1)) {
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

func manualCode() (string, error) {
	ready, err := promptAnswer()
	if err != nil || ready != "ready" {
		return "", authError
	}
	code, err := prompt("C", "Код Яндекса (7 цифр)")
	if err != nil || len(code) != 7 || strings.Trim(code, "0123456789") != "" {
		return "", errors.New("Введите семь цифр с экрана Яндекса")
	}
	return code, nil
}

func yandexLogin(qr bool) (string, error) {
	fields := strings.Fields(appConfig("ya.app", buildYandex))
	if len(fields) < 1 || len(fields) > 2 {
		return "", errors.New("В этой сборке не настроен вход через Яндекс ID. Нужна регистрация приложения CT07.")
	}
	redirect := loginCallback
	if manualYandex() {
		redirect = displayCallback
	}
	username := ""
	if !qr {
		var err error
		username, err = prompt("U", "Логин Яндекса или почта")
		if err != nil {
			return "", err
		}
		username = strings.TrimSpace(username)
		if len(username) == 0 || len(username) > 254 || strings.ContainsAny(username, " \t\r\n") {
			return "", errors.New("Проверьте логин")
		}
	} else if redirect != displayCallback {
		return "", errors.New("Для QR нужен адрес возврата с кодом Яндекса")
	}
	var nonce [56]byte
	if _, err := rand.Read(nonce[:]); err != nil {
		return "", authError
	}
	state := base64.RawURLEncoding.EncodeToString(nonce[:24])
	verifier := base64.RawURLEncoding.EncodeToString(nonce[24:])
	var code string
	var err error
	if qr {
		s, e := qrScreen("W", "Яндекс ID · QR", authorizeURL(fields[0], "", state, verifier, redirect))
		if e != nil {
			return "", e
		}
		emit(s)
		code, err = manualCode()
	} else {
		l, e := net.Listen("tcp4", loginHost)
		if e != nil {
			return "", errors.New("Не удалось открыть окно Яндекс ID")
		}
		defer l.Close()
		done := make(chan string, 1)
		server := &http.Server{Handler: loginHandler(fields[0], username, state, verifier, redirect, done), ReadTimeout: 5 * time.Second, WriteTimeout: 5 * time.Second, MaxHeaderBytes: 8192}
		defer server.Close()
		go server.Serve(l)
		s := screen{mode: "B", title: "http://" + loginHost + "/start/" + state}
		if redirect == displayCallback {
			s.rows = []row{{label: "CODE"}}
			emit(s)
			code, err = manualCode()
		} else {
			emit(s)
			select {
			case code = <-done:
			case <-time.After(5 * time.Minute):
				return "", errors.New("Время входа истекло")
			}
		}
	}
	if err != nil {
		return "", err
	}
	if code == "" {
		return "", errors.New("Яндекс ID не подтвердил вход")
	}
	reply, e := oauth("token", url.Values{"grant_type": {"authorization_code"}, "code": {code}, "client_id": {fields[0]}, "code_verifier": {verifier}})
	if e != nil {
		return "", e
	}
	switch reply.Error {
	case "bad_verification_code", "invalid_grant":
		return "", errors.New("Код неверный или истёк. Начните вход заново")
	case "invalid_client":
		return "", errors.New("Яндекс не принял регистрацию приложения")
	}
	if reply.Error != "" || reply.Token == "" {
		return "", errors.New("Яндекс ID не выдал доступ приложению")
	}
	return reply.Token, nil
}
