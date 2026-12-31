package main

import (
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/url"
	"os"
	"strings"
	"time"
)

type oauthReply struct {
	Code     string `json:"device_code"`
	User     string `json:"user_code"`
	Interval int    `json:"interval"`
	Lifetime int    `json:"expires_in"`
	Token    string `json:"access_token"`
	Error    string `json:"error"`
}

func oauth(path string, form url.Values) (oauthReply, error) {
	var data oauthReply
	client := http.Client{Timeout: 15 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	r, e := client.PostForm("https://oauth.yandex.ru/"+path, form)
	if e != nil {
		return data, offline
	}
	defer r.Body.Close()
	if json.NewDecoder(io.LimitReader(r.Body, 32768)).Decode(&data) != nil {
		return data, offline
	}
	return data, nil
}
func deviceLogin() (string, error) {
	b, e := os.ReadFile("ya.app")
	fields := strings.Fields(string(b))
	if e != nil || len(fields) < 1 || len(fields) > 2 {
		return "", errors.New("Для кода нужен ID приложения Яндекса. На ПК: clients/import-yandex app. Можно войти с OAuth-токеном.")
	}
	a, e := oauth("device/code", url.Values{"client_id": {fields[0]}, "device_name": {"Ctyon CT07"}})
	if e != nil || a.Code == "" || a.User == "" {
		return "", errors.New("Не получен код Яндекса. Проверьте ID приложения.")
	}
	emit(screen{"V", "Яндекс ID", []row{{label: "Откройте на другом устройстве oauth.yandex.ru/device"}, {label: "Код: " + a.User}, {label: "Подтвердите вход"}}})
	form := url.Values{"client_id": {fields[0]}, "grant_type": {"device_code"}, "code": {a.Code}}
	if len(fields) > 1 {
		form.Set("client_secret", fields[1])
	}
	wait := max(5, a.Interval)
	until := time.Now().Add(time.Duration(min(600, a.Lifetime)) * time.Second)
	for time.Now().Before(until) {
		time.Sleep(time.Duration(wait) * time.Second)
		r, e := oauth("token", form)
		if e != nil {
			return "", e
		}
		if r.Token != "" {
			return r.Token, nil
		}
		if r.Error == "slow_down" {
			wait += 5
			continue
		}
		if r.Error != "authorization_pending" {
			return "", authError
		}
	}
	return "", errors.New("Код истёк")
}
