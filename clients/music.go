package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"strconv"
	"strings"
	"time"
)

type track struct {
	ID      json.RawMessage
	Title   string
	Artists []struct{ Name string }
}

const musicURL = "https://api.music.yandex.net"

var noMusic = errors.New("Нужен доступ к Яндекс Музыке. Проверьте вход и права приложения.")

func musicAPI(endpoint, token string) ([]byte, error) {
	// Only metadata paths are accepted. Never follow a redirect with a bearer token.
	switch strings.Split(endpoint, "?")[0] {
	case "/account/status", "/rotor/station/user:onyourwave/tracks":
	default:
		return nil, noMusic
	}
	if token == "" {
		return nil, noMusic
	}
	req, e := http.NewRequest("GET", musicURL+endpoint, nil)
	if e != nil {
		return nil, noMusic
	}
	req.Header.Set("Authorization", "OAuth "+token)
	req.Header.Set("User-Agent", "CT07/0.3 (Linux)")
	c := &http.Client{Timeout: 16 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	resp, e := c.Do(req)
	if e != nil {
		return nil, offline
	}
	defer resp.Body.Close()
	if resp.StatusCode == 401 || resp.StatusCode == 403 {
		return nil, noMusic
	}
	if resp.StatusCode != 200 {
		return nil, fmt.Errorf("Яндекс: HTTP %d", resp.StatusCode)
	}
	return io.ReadAll(io.LimitReader(resp.Body, 2<<20))
}
func verifyAccount(token string) error {
	b, e := musicAPI("/account/status", token)
	if e != nil {
		return e
	}
	var info struct {
		Result struct{ Account struct{ UID json.RawMessage } }
	}
	if json.Unmarshal(b, &info) != nil || len(info.Result.Account.UID) == 0 || string(info.Result.Account.UID) == "null" {
		return noMusic
	}
	return nil
}
func saveYandex(token string) error {
	if e := verifyAccount(token); e != nil {
		return e
	}
	if os.WriteFile("ya.tmp", []byte(token), 0600) != nil || os.Rename("ya.tmp", "ya.token") != nil {
		return errors.New("Не удалось сохранить вход")
	}
	return nil
}
func music(path string) (screen, error) {
	b, _ := os.ReadFile("ya.token")
	token := strings.TrimSpace(string(b))
	switch path {
	case "":
		rows := []row{{"Моя волна", "wave"}, {"Чарт", "chart"}}
		if token == "" {
			rows = append(rows, row{"Войти", "auth"})
		} else {
			rows = append(rows, row{"Проверить аккаунт", "profile"}, row{"Выйти на CT07", "logout"})
		}
		return screen{"M", "Яндекс Музыка", rows}, nil
	case "auth":
		rows := []row{{"По логину Яндекса", "login"}}
		if manualYandex() {
			rows = append(rows, row{"По QR-коду", "yaqr"})
		}
		rows = append(rows, row{"Код устройства", "device"}, row{"OAuth-токен", "token"})
		return screen{"L", "Вход в Яндекс", rows}, nil
	case "login", "yaqr", "device", "token":
		var e error
		if path == "login" || path == "yaqr" {
			token, e = yandexLogin(path == "yaqr")
		} else if path == "device" {
			token, e = deviceLogin()
		} else {
			token, e = prompt("P", "OAuth-токен Яндекса")
		}
		if e != nil {
			return screen{}, e
		}
		if e = saveYandex(strings.TrimSpace(token)); e != nil {
			return screen{}, e
		}
		return music("")
	case "profile":
		if e := verifyAccount(token); e != nil {
			return screen{}, e
		}
		return screen{"E", "Яндекс Музыка", []row{{label: "Аккаунт подключён. Запросите рекомендации в разделе Моя волна."}}}, nil
	case "logout":
		return screen{"L", "Выйти на CT07?", []row{{"Удалить местный токен", "forget"}}}, nil
	case "forget":
		if os.Remove("ya.token") != nil {
			return screen{}, errors.New("Не удалось выйти")
		}
		return music("")
	}
	if strings.HasPrefix(path, "track:") {
		id := strings.TrimPrefix(path, "track:")
		if _, e := strconv.ParseUint(id, 10, 64); e != nil {
			return screen{}, errors.New("Карточка недоступна")
		}
		return qrScreen("Y", "Карточка трека", "https://music.yandex.ru/track/"+id)
	}
	if path == "wave" || strings.HasPrefix(path, "next:") {
		endpoint := "/rotor/station/user:onyourwave/tracks?settings2=true"
		if path != "wave" {
			endpoint += "&queue=" + url.QueryEscape(path[5:])
		}
		data, e := musicAPI(endpoint, token)
		if e != nil {
			return screen{}, e
		}
		s, e := parseMusic(data, "Моя волна")
		if e == nil && len(s.rows) > 0 {
			last := s.rows[len(s.rows)-1].target
			if strings.HasPrefix(last, "track:") {
				s.rows = append(s.rows, row{"Ещё рекомендации", "next:" + last[6:]})
			}
		}
		return s, e
	}
	addr, title := musicURL+"/landing3/chart", "Чарт"
	if strings.HasPrefix(path, "search:") {
		title = "Поиск"
		addr = musicURL + "/search?type=track&page=0&text=" + url.QueryEscape(path[7:])
	}
	data, e := readURL(addr)
	if e != nil {
		return screen{}, e
	}
	return parseMusic(data, title)
}
func parseMusic(data []byte, title string) (screen, error) {
	var x struct {
		Result struct {
			Chart    struct{ Tracks []struct{ Track track } }
			Tracks   struct{ Results []track }
			Sequence []struct{ Track track }
		}
	}
	if json.Unmarshal(data, &x) != nil {
		return screen{}, errors.New("Нет списка треков")
	}
	out := screen{mode: "M", title: title}
	add := func(t track) {
		if t.Title == "" {
			return
		}
		label := t.Title
		if len(t.Artists) > 0 {
			label = t.Artists[0].Name + " - " + label
		}
		out.rows = append(out.rows, row{label, "track:" + strings.Trim(string(t.ID), "\"")})
	}
	for _, v := range x.Result.Chart.Tracks {
		add(v.Track)
	}
	for _, t := range x.Result.Tracks.Results {
		add(t)
	}
	for _, v := range x.Result.Sequence {
		add(v.Track)
	}
	if len(out.rows) == 0 {
		out.title = "Ничего не найдено"
	}
	return out, nil
}
