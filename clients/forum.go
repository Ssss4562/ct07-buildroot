package main

import (
	"bytes"
	"errors"
	"net/url"
	"sort"
	"strings"
	"unicode/utf8"

	"golang.org/x/net/html"
	"golang.org/x/text/encoding/charmap"
)

const board = "https://4pda.to/forum/index.php"
const news = "https://4pda.to/"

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

// The mobile skin labels each forum directly. The classic signed-in skin
// puts its linked name in bold in an IPB table cell. A cell can also list
// hundreds of nested forums in descriptions, which belong one level down.
func forumName(link *html.Node) bool {
	bold, cell := false, false
	for p := link.Parent; p != nil; p = p.Parent {
		switch {
		case has(p, "forumdesc"), has(p, "board-forum-lastpost"), has(p, "globalmesscontent"):
			return false
		case has(p, "board_forum_name"):
			return true
		case p.Data == "b" || p.Data == "strong":
			bold = true
		case p.Data == "td":
			cell = bold
		case p.Data == "table":
			return cell && has(p, "ipbtable")
		}
	}
	return false
}

func postBody(n *html.Node) bool {
	return has(n, "postcolor") || has(n, "postcolor-emoticons") || has(n, "post_body") || strings.HasPrefix(attr(n, "id"), "post-main-")
}

func topicName(link *html.Node, search bool) bool {
	// In the classic skin topic titles are inside a block in the cell.
	// A subforum's last activity is linked directly from the adjacent cell.
	titleBlock := false
	for p := link.Parent; p != nil; p = p.Parent {
		if p.Data == "div" || has(p, "topictitle") {
			titleBlock = true
		}
		if !search && p.Data == "td" && !titleBlock && p.Parent != nil {
			for cell := p.Parent.FirstChild; cell != nil; cell = cell.NextSibling {
				if cell.Data == "td" && cell != p {
					for child := cell.FirstChild; child != nil; child = child.NextSibling {
						if has(child, "forumdesc") || child.Data == "b" || child.Data == "strong" {
							return false
						}
					}
				}
			}
		}
		if postBody(p) || has(p, "globalmesscontent") || has(p, "board-forum-lastpost") || has(p, "topic_body") ||
			has(p, "lastaction") || has(p, "minipagelink") || has(p, "minipagelinklast") {
			return false
		}
	}
	return true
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
func forumDocument(b []byte) (*html.Node, error) {
	if bytes.Contains(bytes.ToLower(b[:min(len(b), 4096)]), []byte("windows-1251")) {
		b, _ = charmap.Windows1251.NewDecoder().Bytes(b)
	}
	return html.Parse(bytes.NewReader(b))
}
func parseForum(path string, b []byte) (screen, error) {
	doc, e := forumDocument(b)
	if e != nil {
		return screen{}, e
	}
	base, _ := url.Parse(path)
	topic := base.Query().Get("showtopic") != ""
	article := !strings.HasPrefix(base.Path, "/forum/") && base.Path != "/" && !strings.HasPrefix(base.Path, "/page/")
	seen := map[string]bool{}
	out := screen{mode: "L", title: "4PDA"}
	var pages []row
	var files []row
	var focus *row
	post := base.Query().Get("p")
	search := base.Query().Get("act") == "search"
	if topic || article {
		out.mode = "R"
	}
	var walk func(*html.Node)
	walk = func(n *html.Node) {
		if n.Data == "script" || n.Data == "style" || n.Data == "form" && !search && !topic {
			return
		}
		if n.Data == "title" {
			out.title = content(n)
		}
		if (topic && postBody(n)) || (article && (n.Data == "p" || n.Data == "h2" || n.Data == "h3")) {
			if topic {
				nodes(n, func(link *html.Node) {
					if link.Data != "a" {
						return
					}
					dest, err := base.Parse(attr(link, "href"))
					if err != nil || dest.Scheme != "https" || dest.Host != "4pda.to" || dest.User != nil || !strings.HasPrefix(dest.Path, "/forum/dl/") || seen[dest.String()] {
						return
					}
					seen[dest.String()] = true
					name := content(link)
					if name == "" {
						name = dest.Path[strings.LastIndex(dest.Path, "/")+1:]
					}
					files = append(files, row{"[Файл] " + fileLabel(name), dest.String()})
				})
			}
			if text := content(n); text != "" {
				if topic && forumID(post) && forumPostID(n) == post {
					focus = &row{label: text}
					return
				}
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
			if text == "" || u.Has("act") && !(search && u.Get("act") == "search") {
				return
			}
			id := dest.String()
			page := has(n.Parent, "pagelink") || has(n.Parent, "pagelinklast") || has(n.Parent, "pagination") || attr(n, "rel") == "next" || has(n, "pagination__next")
			if page && !seen[id] && id != path {
				seen[id] = true
				pages = append(pages, row{"Стр. " + text, id})
				return
			}
			if topic || article {
				return
			}
			switch {
			case u.Get("showforum") != "" && forumName(n):
				id = board + "?showforum=" + url.QueryEscape(u.Get("showforum"))
			case u.Get("showtopic") != "" && (search || base.Query().Has("showforum")) && topicName(n, search):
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
	if len(files) > 0 {
		out.rows = append(files, out.rows...)
	}
	if search {
		if len(out.rows) == 0 && len(pages) == 0 {
			return screen{}, errors.New("4PDA: в ответе поиска нет тем. Проверьте запрос или повторите позже.")
		}
		q := base.Query().Get("query")
		if !utf8.ValidString(q) {
			q, _ = charmap.Windows1251.NewDecoder().String(q)
		}
		q = strings.ToLower(strings.TrimSpace(q))
		if q != "" {
			matches := func(i int) bool { return strings.Contains(strings.ToLower(out.rows[i].label), q) }
			sort.SliceStable(out.rows, func(i, j int) bool { return matches(i) && !matches(j) })
		}
	} else if len(out.rows) == 0 && focus == nil {
		return screen{}, errors.New("Нет открытых записей")
	}
	if len(pages) > 0 && !article {
		if topic {
			out.mode = "T"
		}
		if search {
			out.rows = append(out.rows, pages...)
		} else {
			out.rows = append(pages, out.rows...)
		}
	}
	if focus != nil {
		out.rows = append([]row{*focus}, out.rows...)
	}
	return out, nil
}
