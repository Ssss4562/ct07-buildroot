package main

import (
	"errors"
	"net/url"
	"strconv"
	"strings"
	"unicode/utf8"

	"golang.org/x/net/html"
)

type postResults struct {
	path   string
	list   screen
	detail []screen
}
type forumHit struct {
	topic, title, author, id, body string
}

func forumID(value string) bool {
	return value != "" && len(value) <= 20 && strings.Trim(value, "0123456789") == ""
}
func forumPostID(n *html.Node) string {
	for _, prefix := range []string{"post-main-", "post-", "post_id_", "entry"} {
		if v, found := strings.CutPrefix(attr(n, "id"), prefix); found && forumID(v) {
			return v
		}
	}
	return ""
}

func postSnippet(body, query string) string {
	lower := strings.ToLower(body)
	start := strings.Index(lower, strings.ToLower(query))
	if start < 0 {
		return clean(body, 170)
	}
	pos := utf8.RuneCountInString(lower[:start])
	runes := []rune(body)
	if pos > 8 {
		return "…" + clean(string(runes[pos-8:]), 166)
	}
	return clean(body, 170)
}

// Search pages contain a separate post per result. Keep the full text in the
// worker and send only snippets over the display socket until a row is opened.
func parsePostResults(path, query string, b []byte) (*postResults, error) {
	doc, e := forumDocument(b)
	if e != nil {
		return nil, e
	}
	base, e := url.Parse(path)
	if e != nil {
		return nil, pdaDenied
	}
	out := &postResults{path: path, list: screen{mode: "D", title: "Сообщения · " + query}}
	seen := map[string]bool{}
	var pages []row
	var hit forumHit
	flush := func() {
		if hit.title == "" || hit.body == "" || !forumID(hit.topic) || len(out.detail) >= 120 {
			return
		}
		target := board + "?showtopic=" + hit.topic
		if forumID(hit.id) {
			target += "&view=findpost&p=" + hit.id
			if seen[target] {
				return
			}
			seen[target] = true
		}
		title := hit.title
		if hit.author != "" {
			title = hit.author + " · " + title
		}
		link := "hit:" + strconv.Itoa(len(out.detail))
		out.list.rows = append(out.list.rows, row{postSnippet(hit.body, query) + " · " + title, link})
		out.detail = append(out.detail, screen{"J", hit.title, []row{{title, target}, {label: hit.body}}})
	}
	var walk func(*html.Node)
	walk = func(n *html.Node) {
		if n.Type == html.ElementNode {
			switch n.Data {
			case "script", "style", "textarea", "select", "button":
				return
			}
			if postBody(n) && hit.topic != "" {
				if id := forumPostID(n); id != "" {
					hit.id = id
				}
				if strings.HasPrefix(attr(n, "id"), "post-main-") {
					// The classic skin wraps the post text, footer and controls in this cell.
					var inner *html.Node
					nodes(n, func(c *html.Node) {
						if c != n && inner == nil && postBody(c) {
							inner = c
						}
					})
					if inner != nil {
						n = inner
					}
				}
				hit.body = content(n)
				if hit.body == "" {
					hit.body = "[Вложение]"
				}
				return
			}
			if n.Data == "a" {
				dest, err := base.Parse(attr(n, "href"))
				if err != nil || dest.Host != "4pda.to" || dest.Scheme != "https" || dest.User != nil || dest.Path != "/forum/index.php" {
					return
				}
				q := dest.Query()
				topic := q.Get("showtopic")
				switch {
				case q.Get("act") == "search" && (has(n.Parent, "pagelink") || has(n.Parent, "pagelinklast") || has(n.Parent, "pagination") || attr(n, "rel") == "next" || has(n, "pagination__next")):
					dest.Fragment = ""
					if id := dest.String(); id != path && !seen[id] {
						seen[id] = true
						pages = append(pages, row{"Стр. " + content(n), "posts:" + id})
					}
				case forumID(topic) && (has(n.Parent, "maintitle") || has(n.Parent, "topic_title") || has(n, "topic_title")):
					flush()
					hit = forumHit{topic: topic, title: clean(content(n), 200)}
				case hit.topic != "" && q.Has("showuser") && (has(n.Parent, "normalname") || has(n, "user_name")):
					hit.author = clean(content(n), 72)
				case topic == hit.topic && q.Get("view") == "findpost" && forumID(q.Get("p")) && (has(n, "linkthru") || hit.id == ""):
					hit.id = q.Get("p")
				}
				return
			}
		}
		for ch := n.FirstChild; ch != nil; ch = ch.NextSibling {
			walk(ch)
		}
	}
	walk(doc)
	flush()
	if len(out.detail) == 0 {
		return nil, errors.New("По запросу нет доступных сообщений")
	}
	out.list.rows = append(out.list.rows, pages...)
	return out, nil
}
func (a *forumClient) postPage(path string) (screen, error) {
	if a.posts != nil && path == a.posts.path {
		return a.posts.list, nil
	}
	data, e := a.read(path, nil)
	if e != nil {
		return screen{}, e
	}
	results, e := parsePostResults(path, a.query, data)
	if e != nil {
		return screen{}, e
	}
	a.posts = results
	return results.list, nil
}
