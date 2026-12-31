package main

import (
	"context"
	"crypto/rand"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"
	"syscall"
	"time"

	mx "github.com/MrCatchParkington/go-max-client/maxclient"
	tg "github.com/amarnathcjd/gogram/telegram"
)

var offline = errors.New("Нет связи с сервером. Проверьте сеть и время.")
var authError = errors.New("Вход не выполнен. Закройте и повторите позже.")

func prompt(mode, title string) (string, error) {
	emit(screen{mode: mode, title: title})
	return promptAnswer()
}
func promptAnswer() (string, error) {
	var b [1024]byte
	n, e := syscall.Read(0, b[:])
	if e != nil || n < 2 || b[0] != 'i' {
		return "", authError
	}
	return string(b[1:n]), nil
}
func phone() (string, error) {
	n, e := prompt("N", "Номер с кодом страны")
	n = strings.TrimPrefix(strings.TrimSpace(n), "+")
	if e != nil || len(n) < 7 || len(n) > 15 || strings.Trim(n, "0123456789") != "" {
		return "", errors.New("Проверьте номер")
	}
	return "+" + n, nil
}
func code() (string, error)     { return prompt("C", "Код из Telegram") }
func password() (string, error) { return prompt("P", "Пароль 2FA") }

type telegramClient struct {
	c      *tg.Client
	peers  map[string]tg.InputPeer
	titles map[string]string
}

func (a *telegramClient) open(path string) (screen, error) {
	if a.c == nil {
		var id int32
		var hash string
		b := appConfig("telegram.api", buildTelegram)
		if _, err := fmt.Sscan(b, &id, &hash); err != nil || id <= 0 || len(hash) != 32 || strings.Trim(hash, "abcdefABCDEF0123456789") != "" {
			return screen{}, errors.New("В этой сборке вход в Telegram не настроен. Нужна регистрация приложения CT07.")
		}
		c, e := tg.NewClient(tg.ClientConfig{AppID: id, AppHash: hash, Session: "telegram.session", Timeout: 12, ReqTimeout: 12, NoPreconnect: true, DeviceConfig: tg.DeviceConfig{DeviceModel: "Ctyon CT07", SystemVersion: "Buildroot Linux", AppVersion: "0.3.0", LangCode: "ru", SystemLangCode: "ru"}})
		if e != nil || c.Connect() != nil {
			return screen{}, offline
		}
		a.c = c
	}
	if a.peers == nil {
		ok, _ := a.c.IsAuthorized()
		if !ok {
			switch path {
			case "phone":
				n, e := phone()
				if e != nil {
					return screen{}, e
				}
				yes, e := a.c.Login(n, &tg.LoginOptions{CodeCallback: code, PasswordCallback: password, MaxRetries: 1})
				if e != nil || !yes {
					return screen{}, authError
				}
			case "qr":
				q, e := a.c.QRLogin(tg.QrOptions{PasswordCallback: password, MaxRetries: 1, Timeout: 50})
				if e != nil || qrCode("Telegram", q.Url()) != nil || q.WaitLogin(50) != nil {
					return screen{}, authError
				}
			default:
				return screen{"L", "Вход в Telegram", []row{{"По номеру", "phone"}, {"По QR-коду", "qr"}}}, nil
			}
		}
		a.peers = map[string]tg.InputPeer{}
		a.titles = map[string]string{}
	}
	if p := a.peers[path]; p != nil {
		msgs, e := a.c.GetHistory(p, &tg.HistoryOption{Limit: 35})
		if e != nil {
			return screen{}, offline
		}
		out := screen{mode: "H", title: a.titles[path]}
		for _, v := range msgs {
			if v.Message == nil {
				continue
			}
			name := ""
			if v.Message.Out {
				name = "Я: "
			} else if v.Sender != nil {
				name = v.Sender.FirstName + ": "
			}
			body := v.Message.Message
			if body == "" {
				body = "[Вложение]"
			}
			out.rows = append(out.rows, row{label: name + body})
		}
		return out, nil
	}
	dialogs, e := a.c.GetDialogs(&tg.DialogOptions{Limit: 40})
	if e != nil {
		return screen{}, offline
	}
	out := screen{mode: "L", title: "Telegram"}
	for _, d := range dialogs {
		p, e := d.GetInputPeer(a.c)
		if e != nil {
			continue
		}
		k := fmt.Sprint(d.GetChannelID())
		name := ""
		if d.IsChannel() {
			if v, e := d.GetChannel(a.c); e == nil && v != nil {
				name = v.Title
			}
		} else if d.IsChat() {
			if v, e := d.GetChat(a.c); e == nil && v != nil {
				name = v.Title
			}
		} else if v, e := d.GetUser(a.c); e == nil && v != nil {
			name = strings.TrimSpace(v.FirstName + " " + v.LastName)
		}
		if name == "" {
			name = k
		}
		a.peers[k] = p
		a.titles[k] = name
		out.rows = append(out.rows, row{name, k})
	}
	return out, nil
}
func (a *telegramClient) send(path, msg string) error {
	p := a.peers[path]
	if p == nil {
		return authError
	}
	_, e := a.c.SendMessage(p, msg, &tg.SendOptions{LinkPreview: false, ParseMode: "plain"})
	return e
}

type maxClient struct {
	c        *mx.Client
	auth     mx.QRAuth
	names    map[string]string
	own      int64
	files    map[int]download
	contacts map[int64]string
	list     screen
}

func (a *maxClient) open(path string) (screen, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 180*time.Second)
	defer cancel()
	if path == "" && a.list.mode == "L" {
		return a.list, nil
	}
	if a.c == nil {
		c := mx.New(mx.WithHTTPClient(fileHTTP()))
		b, e := os.ReadFile("max.json")
		saved := e == nil && json.Unmarshal(b, &a.auth) == nil && a.auth.Token != "" && a.auth.DeviceID != ""
		if !saved && path != "qr" && path != "phone" {
			return screen{"L", "Вход в MAX", []row{{"По номеру", "phone"}, {"По QR-коду", "qr"}}}, nil
		}
		if c.Connect(ctx) != nil {
			return screen{}, errors.New("MAX: не открыт WebSocket. Проверьте DNS и сеть.")
		}
		if !saved {
			var auth *mx.QRAuth
			if path == "phone" {
				auth, e = maxPhone(ctx, c)
			} else {
				var link string
				link, e = c.StartQRAuth(ctx)
				if e != nil || qrCode("MAX", link) != nil {
					return screen{}, authError
				}
				auth, e = c.WaitQRAuth(ctx)
			}
			if e != nil && path == "phone" {
				c.Close()
				return screen{}, e
			}
			if e != nil || auth == nil || auth.Token == "" {
				return screen{}, authError
			}
			a.auth = *auth
			b, _ = json.Marshal(a.auth)
			if os.WriteFile("max.tmp", b, 0600) != nil || os.Rename("max.tmp", "max.json") != nil {
				return screen{}, errors.New("Не удалось сохранить вход")
			}
		} else if c.AuthToken(ctx, a.auth.Token, a.auth.DeviceID) != nil {
			return screen{}, authError
		}
		a.c = c
	}
	if title, ok := a.names[path]; ok {
		id, _ := strconv.ParseInt(path, 10, 64)
		resp, e := a.c.InvokeMethod(ctx, mx.OpcodeGetHistory, map[string]any{"chatId": id, "from": time.Now().UnixMilli(), "backward": 35, "forward": 0, "getMessages": true})
		if e != nil {
			return screen{}, offline
		}
		return a.history(id, title, resp.Payload)
	}
	if saved, ok := any(a.c).(interface{ TakeLoginResult() []byte }); ok {
		if initial := saved.TakeLoginResult(); len(initial) > 0 {
			if list, err := a.dialogs(initial); err == nil {
				return list, nil
			}
		}
	}
	// Phone verification provides a token, but hasn't started a session yet.
	if path == "phone" {
		resp, err := a.c.InvokeMethod(ctx, mx.OpcodeLoginByToken, map[string]any{"token": a.auth.Token, "interactive": true, "chatsCount": 40, "chatsSync": 0, "contactsSync": 0, "presenceSync": -1, "draftsSync": 0})
		if err != nil {
			return screen{}, offline
		}
		if list, err := a.dialogs(resp.Payload); err == nil {
			return list, nil
		}
	}
	return a.refresh()
}

// Opcode 53 pages the current session. Repeating login on the same socket
// can produce an error or a delta without a chats array.
func (a *maxClient) refresh() (screen, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 16*time.Second)
	defer cancel()
	resp, err := a.c.InvokeMethod(ctx, 53, map[string]any{"marker": time.Now().UnixMilli(), "count": 40})
	if err == nil && resp.Cmd == 1 {
		if list, err := a.dialogs(resp.Payload); err == nil {
			return list, nil
		}
	}
	if a.list.mode == "L" {
		previous := a.list
		previous.title = "MAX · не обновлено"
		return previous, nil
	}
	if err != nil {
		return screen{}, offline
	}
	return screen{}, errors.New("MAX: нет данных чатов. Откройте MAX снова.")
}
func (a *maxClient) dialogs(b []byte) (screen, error) {
	var raw struct {
		Profile  json.RawMessage
		Chats    []json.RawMessage
		Contacts json.RawMessage
		Error    string
	}
	if json.Unmarshal(b, &raw) != nil || raw.Error != "" {
		return screen{}, errors.New("MAX: неверный ответ")
	}
	var profile struct{ Contact struct{ ID int64 } }
	if json.Unmarshal(raw.Profile, &profile) == nil && profile.Contact.ID > 0 {
		a.own = profile.Contact.ID
	}
	if raw.Chats == nil {
		return screen{}, errors.New("MAX: нет поля chats")
	}
	var chats []dialog
	for _, data := range raw.Chats {
		var key struct{ ID json.Number }
		if json.Unmarshal(data, &key) != nil {
			continue
		}
		id, err := key.ID.Int64()
		if err != nil {
			continue
		}
		var chat dialog
		// Optional previews and participants vary across service messages.
		// Keep valid fields even if one optional field has a different type.
		_ = json.Unmarshal(data, &chat)
		chat.ID = id
		chats = append(chats, chat)
	}
	if len(raw.Chats) > 0 && len(chats) == 0 {
		return screen{}, errors.New("MAX: неизвестный формат чатов")
	}
	var contacts []contact
	_ = json.Unmarshal(raw.Contacts, &contacts)
	a.namesFor(chats, contacts)
	a.names = map[string]string{}
	out := screen{mode: "L", title: "MAX"}
	for _, chat := range chats {
		k := strconv.FormatInt(chat.ID, 10)
		name := chat.Title
		if name == "" {
			name = a.contacts[chat.peer(a.own)]
			if name == "" && chat.Type == "DIALOG" && chat.ID == 0 {
				name = "Избранное"
			}
			if name == "" {
				name = clean(chat.LastMessage.Text, 92)
			}
			if name == "" {
				name = "Диалог " + k
			}
		}
		a.names[k] = name
		out.rows = append(out.rows, row{name, k})
	}
	a.list = out
	return out, nil
}
func (a *maxClient) send(path, msg string) error {
	if _, ok := a.names[path]; !ok {
		return authError
	}
	id, e := strconv.ParseInt(path, 10, 64)
	if e != nil {
		return e
	}
	ctx, cancel := context.WithTimeout(context.Background(), 16*time.Second)
	defer cancel()
	_, e = a.c.SendMessage(ctx, id, msg)
	return e
}

// Request a code only after the user selects phone login and confirms their number.
// Some MAX accounts and server versions only permit QR login.
func maxPhone(ctx context.Context, c *mx.Client) (*mx.QRAuth, error) {
	n, e := phone()
	if e != nil {
		return nil, e
	}
	var id [16]byte
	if _, e = rand.Read(id[:]); e != nil {
		return nil, e
	}
	id[6] = id[6]&15 | 64
	id[8] = id[8]&63 | 128
	device := fmt.Sprintf("%x-%x-%x-%x-%x", id[:4], id[4:6], id[6:8], id[8:10], id[10:])
	init, e := c.InvokeMethod(ctx, mx.OpcodeHello, map[string]any{"deviceId": device, "userAgent": map[string]any{
		"deviceType": "WEB", "locale": "ru", "deviceLocale": "ru", "deviceName": "Ctyon CT07", "headerUserAgent": "CT07/0.3 (Linux)", "appVersion": mx.AppVersion, "osVersion": "Linux", "screen": "240x320 1.0x", "timezone": "Europe/Moscow"}})
	if e != nil {
		return nil, offline
	}
	var hello struct {
		Enabled *bool `json:"phone-auth-enabled"`
		Error   string
	}
	if json.Unmarshal(init.Payload, &hello) != nil || hello.Error != "" || hello.Enabled != nil && !*hello.Enabled {
		return nil, authError
	}
	check, e := verifyMAX(ctx, c, n)
	if e != nil {
		return nil, e
	}
	request := map[string]any{"phone": n, "type": "START_AUTH", "language": "ru"}
	if check != "" {
		request["captchaToken"] = check
	}
	challenge, e := c.InvokeMethod(ctx, mx.OpcodeSendCode, request)
	if e != nil {
		return nil, offline
	}
	var ch struct {
		Token, Error  string
		CallOutParams *struct{}
	}
	if json.Unmarshal(challenge.Payload, &ch) != nil {
		return nil, authError
	}
	if ch.Error != "" || ch.Token == "" {
		return nil, maxFailure(ch.Error)
	}
	if ch.CallOutParams != nil {
		return nil, errors.New("MAX требует проверку звонком. Используйте QR.")
	}
	v, e := prompt("C", "Код из MAX")
	if e != nil {
		return nil, e
	}
	result, e := c.InvokeMethod(ctx, mx.OpcodeSignIn, map[string]any{"token": ch.Token, "verifyCode": v, "authTokenType": "CHECK_CODE"})
	if e != nil {
		return nil, offline
	}
	var reply struct {
		TokenAttrs struct{ Login struct{ Token string } }
		Error      string
	}
	if json.Unmarshal(result.Payload, &reply) != nil {
		return nil, authError
	}
	if reply.Error != "" {
		return nil, maxFailure(reply.Error)
	}
	if reply.TokenAttrs.Login.Token == "" {
		return nil, authError
	}
	return &mx.QRAuth{Token: reply.TokenAttrs.Login.Token, DeviceID: device}, nil
}
