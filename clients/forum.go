package main

import (
	"bytes"
	"errors"
	"golang.org/x/net/html"
	"golang.org/x/text/encoding/charmap"
	"net/url"
	"strings"
)

const board = "https://4pda.to/forum/index.php"
const news = "https://4pda.to/"

func forum(path string) (screen, error) {
	if path == "" {
		return screen{"L", "4PDA", []row{{"Форум", board}, {"Новости", news}}}, nil
	}
	b, e := readURL(path)
	if e != nil {
		return screen{}, e
	}
	return parseForum(path, b)
}
func attr(n *html.Node, key string) string {
	for _, a := range n.Attr {
		if a.Key == key {
			return a.Val
		}
	}
	return ""
}
func has(n *html.Node, cl string) bool {
	return n != nil && strings.Contains(" "+attr(n, "class")+" ", " "+cl+" ")
}
func content(n *html.Node) string {
	var b strings.Builder
	var walk func(*html.Node)
	walk = func(p *html.Node) {
		if p.Type == html.TextNode {
			b.WriteString(p.Data)
			b.WriteByte(' ')
			return
		}
		if p.Data == "script" || p.Data == "style" || p.Data == "form" {
			return
		}
		for q := p.FirstChild; q != nil; q = q.NextSibling {
			walk(q)
		}
	}
	walk(n)
	return clean(b.String(), 12000)
}
func parseForum(path string, b []byte) (screen, error) {
	if bytes.Contains(bytes.ToLower(b[:min(len(b), 4096)]), []byte("windows-1251")) {
		b, _ = charmap.Windows1251.NewDecoder().Bytes(b)
	}
	doc, e := html.Parse(bytes.NewReader(b))
	if e != nil {
		return screen{}, e
	}
	base, _ := url.Parse(path)
	topic := base.Query().Get("showtopic") != ""
	article := !strings.HasPrefix(base.Path, "/forum/") && base.Path != "/" && !strings.HasPrefix(base.Path, "/page/")
	seen := map[string]bool{}
	out := screen{mode: "L", title: "4PDA"}
	var pages []row
	if topic || article {
		out.mode = "R"
	}
	var walk func(*html.Node)
	walk = func(n *html.Node) {
		if n.Data == "script" || n.Data == "style" || n.Data == "form" {
			return
		}
		if n.Data == "title" {
			out.title = content(n)
		}
		if (topic && (has(n, "postcolor") || has(n, "post_body") || strings.HasPrefix(attr(n, "id"), "post-main-"))) || (article && (n.Data == "p" || n.Data == "h2" || n.Data == "h3")) {
			if text := content(n); text != "" {
				out.rows = append(out.rows, row{label: text})
				return
			}
		}
		if n.Data == "a" {
			dest, e := base.Parse(attr(n, "href"))
			if e != nil || dest.User != nil || dest.Host != "4pda.to" || dest.Scheme != "https" {
				return
			}
			text := content(n)
			u := dest.Query()
			if text == "" || u.Has("act") {
				return
			}
			id := dest.String()
			page := has(n.Parent, "pagelink") || has(n.Parent, "pagination") || attr(n, "rel") == "next" || has(n, "pagination__next")
			if page && !seen[id] && id != path {
				seen[id] = true
				pages = append(pages, row{"Стр. " + text, id})
				return
			}
			if topic || article {
				return
			}
			switch {
			case u.Has("showforum") && has(n.Parent, "board_forum_name"):
				id = board + "?showforum=" + url.QueryEscape(u.Get("showforum"))
			case u.Has("showtopic") && base.Query().Has("showforum") && len(text) > 4:
				id = board + "?showtopic=" + url.QueryEscape(u.Get("showtopic"))
			case has(n.Parent, "list-post-title"):
			default:
				return
			}
			if !seen[id] {
				seen[id] = true
				out.rows = append(out.rows, row{text, id})
			}
		}
		for p := n.FirstChild; p != nil; p = p.NextSibling {
			walk(p)
		}
	}
	walk(doc)
	if article && len(out.rows) > 0 {
		var chunks []row
		var part string
		for _, r := range out.rows {
			if len(part)+len(r.label) > 2200 && part != "" {
				chunks = append(chunks, row{label: part})
				part = ""
			}
			part += r.label + " "
		}
		if part != "" {
			chunks = append(chunks, row{label: part})
		}
		out.rows = chunks
	}
	if len(out.rows) == 0 {
		return screen{}, errors.New("Нет открытых записей")
	}
	if len(pages) > 0 && !article {
		if topic {
			out.mode = "T"
		}
		out.rows = append(out.rows, pages...)
	}
	return out, nil
}
