package main

import (
	"context"
	"encoding/json"
	"strconv"
	"strings"
	"time"
)

type contactName struct{ FirstName, LastName, Name, Type string }
type contact struct {
	ID                  int64
	Names               []contactName
	FirstName, LastName string
}

func (v contact) label() string {
	best := strings.TrimSpace(v.FirstName + " " + v.LastName)
	for _, n := range v.Names {
		label := strings.TrimSpace(n.Name)
		if label == "" {
			label = strings.TrimSpace(n.FirstName + " " + n.LastName)
		}
		if label == "" {
			continue
		}
		if n.Type == "CUSTOM" || n.Type == "LOCAL" || n.Type == "PHONEBOOK" {
			return label
		}
		if best == "" {
			best = label
		}
	}
	return best
}

type dialog struct {
	ID           int64
	Title, Type  string
	Participants map[string]json.RawMessage
	LastMessage  struct {
		Sender int64
		Text   string
	}
}

func (d dialog) peer(self int64) int64 {
	if d.Title != "" || len(d.Participants) > 2 {
		return 0
	}
	for key := range d.Participants {
		v, e := strconv.ParseInt(key, 10, 64)
		if e == nil && v != self && v > 0 {
			return v
		}
	}
	if d.LastMessage.Sender != self && d.LastMessage.Sender > 0 {
		return d.LastMessage.Sender
	}
	if d.Type == "DIALOG" && self > 0 && d.ID > 0 {
		return self ^ d.ID
	}
	return 0
}
func (a *maxClient) namesFor(chats []dialog, known []contact) {
	if a.contacts == nil {
		a.contacts = map[int64]string{}
	}
	for _, c := range known {
		if s := c.label(); s != "" {
			a.contacts[c.ID] = s
		}
	}
	var ids []int64
	seen := map[int64]bool{}
	for _, chat := range chats {
		id := chat.peer(a.own)
		if id != 0 && a.contacts[id] == "" && !seen[id] {
			ids = append(ids, id)
			seen[id] = true
		}
	}
	if len(ids) == 0 || a.c == nil {
		return
	}
	ctx, cancel := context.WithTimeout(context.Background(), 8*time.Second)
	defer cancel()
	packet, e := a.c.ResolveUsers(ctx, ids)
	if e != nil {
		return
	}
	var list struct {
		Contacts []contact
		Users    []contact
	}
	if json.Unmarshal(packet.Payload, &list) != nil {
		return
	}
	for _, c := range append(list.Contacts, list.Users...) {
		if s := c.label(); s != "" {
			a.contacts[c.ID] = s
		}
	}
}
