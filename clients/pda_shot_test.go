package main

import (
	"bytes"
	"crypto/md5"
	"fmt"
	"image"
	"image/jpeg"
	"image/png"
	"io"
	"net/http"
	"os"
	"strings"
	"testing"
)

func TestSpoilerReply(t *testing.T) {
	for _, typ := range []string{"shot", "jpg", "png"} {
		t.Run(typ, func(t *testing.T) { testPictureReply(t, typ) })
	}
}

func testPictureReply(t *testing.T, typ string) {
	t.Chdir(t.TempDir())
	const topic = board + "?showtopic=77"
	const form = `<form method="post"><input type=hidden name=act value=Post><input type=hidden name=CODE value=3>
    <input type=hidden name=t value=77><input type=hidden name=topic_id value=77>
    <input type=hidden name=auth_key value=test><textarea name=post></textarea>
    <input type=hidden name=file-list value=""><div data-forum-attach='{"request":{"url":"https://4pda.to/forum/index.php?act=attach","paramAction":"code"},"maxSize":201326592,"relId":0}'><input type=file name="FILE_UPLOAD[]"></div></form>`
	var buf bytes.Buffer
	var err error
	ext, mime, title, caption := "png", "image/png", "Фото", "Тест / фото\nПривет!"
	switch typ {
	case "jpg":
		ext, mime = "jpg", "image/jpeg"
		err = jpeg.Encode(&buf, image.NewRGBA(image.Rect(0, 0, 480, 640)), nil)
	case "png":
		err = png.Encode(&buf, image.NewRGBA(image.Rect(0, 0, 320, 120)))
	case "shot":
		title, caption = "Скриншот CT07", ""
		err = png.Encode(&buf, image.NewRGBA(image.Rect(0, 0, 240, 320)))
	}
	if err != nil {
		t.Fatal(err)
	}
	data := buf.Bytes()
	hash := fmt.Sprintf("%x", md5.Sum(data))
	name := "CT07_" + hash[:10] + "." + ext
	record := fmt.Sprintf("51\x02name\x02%s\x02icon\x02%d\x02%s", ext, len(data), hash)
	file, e := os.CreateTemp(".", "shot")
	if e != nil {
		t.Fatal(e)
	}
	defer file.Close()
	if _, e = file.Write(data); e != nil {
		t.Fatal(e)
	}
	for _, scenario := range []string{"upload", "duplicate", "rejected", "mismatch", "unknown"} {
		t.Run(scenario, func(t *testing.T) {
			a := newForum()
			a.topic = topic
			a.signed = true
			calls, uploads, posts := 0, 0, 0
			a.client.Transport = forumTransport(func(r *http.Request) (*http.Response, error) {
				calls++
				b := ""
				switch r.URL.String() {
				case board + "?act=Post&CODE=02&t=77":
					if r.Method != "GET" {
						t.Fatal("expected read-only form request")
					}
					b = form
					if scenario == "mismatch" {
						b = strings.ReplaceAll(b, "value=77", "value=78")
					}
				case attachURL:
					if r.Method != "POST" || r.FormValue("topic_id") != "77" {
						t.Fatal("wrong topic")
					}
					switch r.FormValue("code") {
					case "check":
						if r.FormValue("name") != name || r.FormValue("md5") != hash {
							t.Fatal("invalid file check")
						}
						b = "0"
						if scenario == "duplicate" {
							b = "\x03" + record + "\x03"
						}
						if scenario == "rejected" {
							b = "-1"
						}
					case "upload":
						uploads++
						f, h, e := r.FormFile("FILE_UPLOAD[]")
						if e != nil {
							t.Fatal(e)
						}
						got, _ := io.ReadAll(f)
						f.Close()
						if !bytes.Equal(got, data) || h.Filename != name || h.Header.Get("Content-Type") != mime {
							t.Fatal("file changed")
						}
						b = record + "\x04other"
					default:
						t.Fatal("unexpected action")
					}
				case board:
					posts++
					prefix := caption
					if prefix != "" {
						prefix += "\n\n"
					}
					expected, _ := pdaText(prefix + "[spoiler=" + title + "]\n[attachment=\"51:" + name + "\"]\n[/spoiler]")
					if r.Method != "POST" || r.FormValue("post") != expected || r.FormValue("file-list") != "51" || r.FormValue("t") != "77" || r.FormValue("auth_key") != "test" {
						t.Fatal("incorrect reply")
					}
					b = `<div id="post-main-42"><a href="/forum/dl/post/51/abc.png"></a></div>`
					if scenario == "unknown" {
						b = "unexpected reply"
					}
				default:
					t.Fatal("unexpected URL")
				}
				return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(b)), Header: http.Header{}, Request: r}, nil
			})
			send := func(path string) error {
				if typ == "shot" {
					return a.sendShot(path, file)
				}
				return a.postPicture(path, caption, file, false)
			}
			if a.postPicture(topic, "😀", file, false) == nil || calls != 0 {
				t.Fatal("uploaded before validating text")
			}
			if send(topic+"0") == nil || calls != 0 {
				t.Fatal("wrong topic not rejected")
			}
			file.Seek(0, 0)
			err := send(topic)
			switch scenario {
			case "mismatch", "rejected":
				if err == nil || posts != 0 || uploads != 0 {
					t.Fatal("must stop before uploading")
				}
			case "unknown":
				if err != pdaUnknown || posts != 1 {
					t.Fatal("ambiguous delivery")
				}
			default:
				if err != nil || posts != 1 || scenario == "duplicate" && uploads != 0 || scenario == "upload" && uploads != 1 {
					t.Fatal(err, posts, uploads)
				}
			}
			if posts == 1 && (send(topic) == nil || posts != 1) {
				t.Fatal("replayed")
			}
		})
	}
}
