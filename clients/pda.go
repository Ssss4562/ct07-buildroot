package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"image/color"
	"image/gif"
	"io"
	"mime"
	"net/http"
	"net/http/cookiejar"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"golang.org/x/net/html"
	"golang.org/x/net/publicsuffix"
	"golang.org/x/text/encoding/charmap"
)

const pdaAuth = board + "?act=auth"

var pdaDenied = errors.New("4PDA ограничил доступ. Проверьте вход или попробуйте позже.")
var pdaLogin = errors.New("Войдите в 4PDA через меню клиента")
var pdaUnknown = errors.New("Проверьте ответ в теме перед повторной отправкой")

type forumClient struct {
	qms    qmsState
	client *http.Client
	signed bool
	topic  string
	reply  url.Values
	search string
	query  string
	posts  *postResults
}

func newForum() *forumClient {
	jar, _ := cookiejar.New(&cookiejar.Options{PublicSuffixList: publicsuffix.List})
	c := &forumClient{client: &http.Client{Timeout: 25 * time.Second, Jar: jar, CheckRedirect: func(r *http.Request, via []*http.Request) error {
		if r.URL.Scheme != "https" || r.URL.User != nil || r.URL.Host != "4pda.to" || len(via) > 4 || r.Method != http.MethodGet {
			return http.ErrUseLastResponse
		}
		return nil
	}}}
	if b, e := os.ReadFile("forum.json"); e == nil {
		var cookies []*http.Cookie
		if json.Unmarshal(b, &cookies) == nil && len(cookies) > 0 {
			u, _ := url.Parse(board)
			for _, v := range cookies {
				if v != nil {
					v.Path = "/"
					v.Domain = ""
					v.Secure = true
					jar.SetCookies(u, []*http.Cookie{v})
				}
			}
			c.signed = len(jar.Cookies(u)) > 0
		}
	}
	return c
}
func (a *forumClient) request(addr string, form url.Values) (*http.Response, error) {
	u, e := url.Parse(addr)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Host != "4pda.to" {
		return nil, pdaDenied
	}
	method := "GET"
	var body io.Reader
	if form != nil {
		if addr != pdaAuth && addr != board {
			return nil, pdaDenied
		}
		method = "POST"
		body = strings.NewReader(form.Encode())
	}
	req, e := http.NewRequest(method, addr, body)
	if e != nil {
		return nil, pdaDenied
	}
	req.Header.Set("User-Agent", "CT07/0.3 (Linux; mobile)")
	if form != nil {
		req.Header.Set("Content-Type", "application/x-www-form-urlencoded")
		req.Header.Set("Origin", "https://4pda.to")
		req.Header.Set("Referer", addr)
	}
	r, e := a.client.Do(req)
	if e != nil {
		return nil, offline
	}
	if r.StatusCode != 200 {
		r.Body.Close()
		return nil, pdaDenied
	}
	return r, nil
}
func (a *forumClient) read(addr string, form url.Values) ([]byte, error) {
	r, e := a.request(addr, form)
	if e != nil {
		return nil, e
	}
	defer r.Body.Close()
	b, e := io.ReadAll(io.LimitReader(r.Body, 4<<20))
	if e != nil || len(b) == 4<<20 {
		return nil, errors.New("4PDA: ошибка загрузки страницы")
	}
	return b, nil
}
func pdaText(value string) (string, error) {
	b, e := charmap.Windows1251.NewEncoder().Bytes([]byte(value))
	if e != nil {
		return "", errors.New("4PDA не принимает эти символы")
	}
	return string(b), nil
}
func nodes(n *html.Node, each func(*html.Node)) {
	if n == nil || n.Data == "script" || n.Data == "style" {
		return
	}
	if n.Type == html.ElementNode {
		each(n)
	}
	for ch := n.FirstChild; ch != nil; ch = ch.NextSibling {
		nodes(ch, each)
	}
}
func pdaForm(data []byte, login bool) (url.Values, string) {
	root, _ := html.Parse(bytes.NewReader(data))
	var result url.Values
	var captcha string
	nodes(root, func(f *html.Node) {
		if f.Data != "form" || !strings.EqualFold(attr(f, "method"), "post") || result != nil {
			return
		}
		if login && attr(f, "id") != "auth" {
			return
		}
		v := url.Values{}
		post := false
		nodes(f, func(n *html.Node) {
			if n.Data == "textarea" && strings.EqualFold(attr(n, "name"), "Post") {
				v.Set(attr(n, "name"), "")
				post = true
			}
			if n.Data == "input" && strings.EqualFold(attr(n, "type"), "hidden") && attr(n, "name") != "" {
				v.Set(attr(n, "name"), attr(n, "value"))
			}
			if login && n.Data == "img" && strings.HasPrefix(attr(n, "src"), "https://4pda.to/s/") {
				captcha = attr(n, "src")
			}
		})
		if login || post && strings.EqualFold(v.Get("act"), "Post") && v.Get("t") != "" {
			result = v
		}
	})
	return result, captcha
}
func captchaScreen(b []byte) (screen, error) {
	cfg, e := gif.DecodeConfig(bytes.NewReader(b))
	if e != nil || cfg.Width != 240 || cfg.Height != 100 {
		return screen{}, pdaDenied
	}
	img, e := gif.Decode(bytes.NewReader(b))
	if e != nil {
		return screen{}, pdaDenied
	}
	s := screen{mode: "G", title: "Код с картинки"}
	for y := 0; y < 100; y++ {
		var line [240]byte
		for x := range line {
			line[x] = 'A' + color.GrayModel.Convert(img.At(x, y)).(color.Gray).Y/16
		}
		s.rows = append(s.rows, row{label: string(line[:])})
	}
	return s, nil
}
func (a *forumClient) login() error {
	user, e := prompt("U", "Логин 4PDA")
	if e != nil {
		return e
	}
	pass, e := prompt("P", "Пароль 4PDA")
	if e != nil {
		return e
	}
	data, e := a.read(pdaAuth, nil)
	if e != nil {
		return e
	}
	v, src := pdaForm(data, true)
	if v == nil || src == "" || !v.Has("captcha-sig") || !v.Has("captcha-time") {
		return pdaDenied
	}
	pic, e := a.read(src, nil)
	if e != nil {
		return e
	}
	s, e := captchaScreen(pic)
	if e != nil {
		return e
	}
	emit(s)
	answer, e := promptAnswer()
	if e != nil {
		return e
	}
	for k, value := range map[string]string{"login": user, "password": pass, "captcha": answer} {
		field, e := pdaText(value)
		if e != nil {
			return e
		}
		v.Set(k, field)
	}
	v.Set("return", board)
	v.Set("remember", "1")
	data, e = a.read(pdaAuth, v)
	if e != nil {
		return e
	}
	if !bytes.Contains(bytes.ToLower(data), []byte("action=logout")) && !bytes.Contains(bytes.ToLower(data), []byte("act=logout")) {
		data, e = a.read(board, nil)
		if e != nil {
			return e
		}
		lower := bytes.ToLower(data)
		if !bytes.Contains(lower, []byte("action=logout")) && !bytes.Contains(lower, []byte("act=logout")) {
			return errors.New("Проверьте логин, пароль и код с картинки")
		}
	}
	u, _ := url.Parse(board)
	cookies := a.client.Jar.Cookies(u)
	if len(cookies) == 0 {
		return authError
	}
	encoded, _ := json.Marshal(cookies)
	if os.WriteFile("forum.tmp", encoded, 0600) != nil || os.Rename("forum.tmp", "forum.json") != nil {
		return errors.New("Не удалось сохранить вход")
	}
	a.signed = true
	return nil
}
func (a *forumClient) open(path string) (screen, error) {
	if path == "qms" || strings.HasPrefix(path, "qms/") {
		a.topic = ""
		a.reply = nil
		return a.openQMS(path)
	}
	a.qms = qmsState{}
	if key, ok := strings.CutPrefix(path, "hit:"); ok {
		i, e := strconv.Atoi(key)
		if e != nil || a.posts == nil || i < 0 || i >= len(a.posts.detail) {
			return screen{}, errors.New("Результат недоступен")
		}
		return a.posts.detail[i], nil
	}
	if addr, ok := strings.CutPrefix(path, "posts:"); ok {
		return a.postPage(addr)
	}
	switch path {
	case "login":
		if e := a.login(); e != nil {
			return screen{}, e
		}
		return a.open("")
	case "forget":
		if e := os.Remove("forum.json"); e != nil && !os.IsNotExist(e) {
			return screen{}, e
		}
		*a = *newForum()
		return a.open("")
	case "":
		a.search = ""
		a.query = ""
		a.posts = nil
		rows := []row{{"Форум", board}, {"Новости", news}, {"Поиск тем", "find"}, {"Поиск сообщений", "messages"}, {"QMS · Личные сообщения", "qms"}}
		if a.signed {
			rows = append(rows, row{"Выйти на CT07", "forget"})
		} else {
			rows = append(rows, row{"Войти", "login"})
		}
		return screen{"L", "4PDA", rows}, nil
	case "find", "messages":
		if a.search != "" {
			if path == "messages" {
				return a.postPage(a.search)
			}
			path = a.search
			break
		}
		messages := path == "messages"
		title := "Поиск тем"
		if messages {
			title = "Поиск сообщений"
		}
		q, e := prompt("S", title)
		if e != nil {
			return screen{}, e
		}
		a.query = strings.TrimSpace(q)
		if a.query == "" {
			return screen{}, errors.New("Введите запрос")
		}
		text, e := pdaText(a.query)
		if e != nil {
			return screen{}, e
		}
		path = board + "?act=search&source=all&forums=all&subforums=1&query=" + url.QueryEscape(text)
		a.search = path
		if messages {
			return a.postPage(path)
		}
	}
	b, e := a.read(path, nil)
	if e != nil {
		return screen{}, e
	}
	page, e := parseForum(path, b)
	if e != nil {
		return screen{}, e
	}
	u, _ := url.Parse(path)
	a.topic = ""
	a.reply = nil
	if id := u.Query().Get("showtopic"); id != "" {
		a.topic = path
		page.mode = "T"
		form, _ := pdaForm(b, false)
		if form.Get("t") == id {
			a.reply = form
		}
	}

	return page, nil
}
func (a *forumClient) send(path, msg string) error {
	if !a.signed {
		return pdaLogin
	}
	if path != a.topic || a.reply == nil {
		return errors.New("В этой теме нет формы быстрого ответа")
	}
	body, e := pdaText(msg)
	if e != nil {
		return e
	}
	v := a.reply
	a.reply = nil
	if v.Has("post") {
		v.Set("post", body)
	} else {
		v.Set("Post", body)
	}
	b, e := a.read(board, v)
	if e != nil || !bytes.Contains(b, []byte("post-main-")) {
		return pdaUnknown
	}
	return nil
}
func (a *forumClient) download(page screen, index string, f *os.File) (string, error) {
	i, e := strconv.Atoi(index)
	if e != nil || i < 0 || i >= len(page.rows) {
		return "", pdaDenied
	}
	addr := page.rows[i].target
	if !strings.HasPrefix(addr, "https://4pda.to/forum/dl/") {
		return "", errors.New("Выберите строку с файлом")
	}
	r, e := a.request(addr, nil)
	if e != nil {
		return "", e
	}
	defer r.Body.Close()
	if strings.HasPrefix(strings.ToLower(r.Header.Get("Content-Type")), "text/html") {
		return "", pdaLogin
	}
	if r.ContentLength > transferLimit {
		return "", errors.New("Файл больше 16 МиБ")
	}
	_, params, _ := mime.ParseMediaType(r.Header.Get("Content-Disposition"))
	name := params["filename"]
	if name == "" {
		u, _ := url.Parse(addr)
		name = filepath.Base(u.Path)
	}
	n, e := io.Copy(f, io.LimitReader(r.Body, transferLimit+1))
	if e != nil || n <= 0 || n > transferLimit || r.ContentLength >= 0 && n != r.ContentLength || f.Sync() != nil {
		return "", errors.New("Неполная загрузка")
	}
	return fileLabel(name), nil
}

func filterForumPage(page screen, term string) screen {
	term = strings.ToLower(strings.TrimSpace(term))
	filtered := screen{mode: page.mode, title: "Найдено · " + page.title}
	for _, r := range page.rows {
		if strings.Contains(strings.ToLower(r.label), term) {
			filtered.rows = append(filtered.rows, r)
		}
	}
	if len(filtered.rows) == 0 {
		filtered.title = "Нет совпадений"
	}
	return filtered
}
