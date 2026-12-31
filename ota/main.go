//go:build !pack

package main

import (
	"bufio"
	"bytes"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

//go:embed verify.key
var key string
var state = installation{"/ct07-system/os/current/usr", "/ct07-system/.symlinux-ota"}
var network = &http.Client{Timeout: 240 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return invalid }}

func report(text string) { fmt.Println(text); _ = atomic("/run/symlinux-status", []byte(text)) }
func get(name string) (io.ReadCloser, error) {
	r, e := network.Get(channel + name)
	if e != nil {
		return nil, errors.New("Проверьте интернет и дату")
	}
	if r.StatusCode != 200 {
		r.Body.Close()
		return nil, fmt.Errorf("Сервер обновлений HTTP %d", r.StatusCode)
	}
	return r.Body, nil
}
func read(p string) string { b, _ := os.ReadFile(p); return strings.TrimSpace(string(b)) }
func allowed() error {
	cam, e := os.ReadFile("/usr/lib/ct07-camera/camera-files.sha256")
	if e != nil || fmt.Sprintf("%x", sha256.Sum256(cam)) != "7f810ca733830eb3f4e3a83180779d5cf8e5ffe4201fcdb40fd7109895ea2280" || read("/sys/class/block/mmcblk0p20/start") != "360448" || read("/sys/class/block/mmcblk0p20/size") != "2523136" {
		return errors.New("Нужна разметка и драйверы CT07")
	}
	if !strings.Contains(read("/sys/class/block/mmcblk0p20/uevent"), "PARTNAME=system") ||
		!strings.Contains(read("/proc/mounts"), "/dev/mmcblk0p20 /ct07-system ext4 rw,") ||
		!strings.Contains(read("/proc/mounts"), "/dev/mmcblk0p20 /usr ext4 rw,") ||
		read("/etc/epoch") == "" || read("/etc/epoch") != read("/ct07-system/os/current/.build") {
		return errors.New("Нужна установка CT07 на C:")
	}
	for _, n := range []string{"/etc/ct07-buildroot", "/run/system-ready", "/usr/bin/ct07-app", "/usr/bin/ct07-clients", "/ct07-system/ct07-online/chrome", "/ct07-system/ct07-art/notpipe/launch"} {
		if _, e := os.Stat(n); e != nil {
			return errors.New("Нужна полная сборка 0.4.0")
		}
	}
	return nil
}
func idle() error {
	if !strings.HasPrefix(read("/run/call"), "0 ") {
		return errors.New("Дождитесь окончания вызова")
	}
	var percent int
	fmt.Sscan(read("/sys/class/power_supply/battery/capacity"), &percent)
	if percent < 25 && (read("/sys/class/power_supply/battery/status") != "Charging" || percent < 5) {
		return errors.New("Подключите зарядку")
	}
	return nil
}
func checkLatest(pub ed25519.PublicKey) (manifest, error) {
	b, e := get("latest.json")
	if e != nil {
		return manifest{}, e
	}
	defer b.Close()
	data, e := io.ReadAll(io.LimitReader(b, 2049))
	if e != nil {
		return manifest{}, e
	}
	return verify(data, pub)
}
func run(op string) error {
	if e := allowed(); e != nil {
		return e
	}
	if e := os.MkdirAll(state.base, 0700); e != nil {
		return e
	}
	lock, e := os.OpenFile(state.path("lock"), os.O_CREATE|os.O_RDWR, 0600)
	if e != nil {
		return e
	}
	defer lock.Close()
	if syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB) != nil {
		return errors.New("Обновление занято")
	}
	if _, e := os.Stat(state.path("pending")); e == nil {
		if e = idle(); e != nil {
			return e
		}
		if e = state.recover(); e != nil {
			return e
		}
		report("!Восстановлена прежняя версия")
		return nil
	}
	if op == "rollback" {
		if e = idle(); e != nil {
			return e
		}
		if e = state.rollback(); e != nil {
			return e
		}
		report("!Предыдущая версия восстановлена")
		return nil
	}
	raw, err := hex.DecodeString(strings.TrimSpace(key))
	if err != nil || len(raw) != 32 {
		return invalid
	}
	pub := ed25519.PublicKey(raw)
	cur, err := state.current()
	if err != nil {
		return err
	}
	var in io.ReadCloser
	var requested manifest
	if op == "local" {
		for _, base := range []string{"/run/internal/Downloads", "/run/card"} {
			f, e := os.OpenFile(filepath.Join(base, "SymLinux-CT07.ota"), os.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
			if e == nil {
				if st, e := f.Stat(); e == nil && st.Mode().IsRegular() {
					in = f
					break
				}
				f.Close()
			}
		}
		if in == nil {
			return errors.New("Нет SymLinux-CT07.ota")
		}
	} else {
		report("Проверка обновлений…")
		requested, err = checkLatest(pub)
		if err != nil {
			return err
		}
		if requested.Sequence <= cur.Seq {
			report("Установлена последняя версия")
			return nil
		}
		if op == "check" {
			report(fmt.Sprintf("Доступна %s · %.1f МБ", requested.Version, float64(requested.Size)/1048576))
			return nil
		}
		if op != "install" {
			return invalid
		}
		in, err = get(requested.SHA256 + ".ota")
		if err != nil {
			return err
		}
	}
	defer in.Close()
	rd := bufio.NewReader(in)
	hdr, e := rd.ReadSlice('\n')
	if e != nil {
		return invalid
	}
	m, e := verify(hdr, pub)
	if e != nil || op == "install" && m != requested {
		return invalid
	}
	if m.Sequence <= cur.Seq {
		return errors.New("Версия уже установлена")
	}
	if e = idle(); e != nil {
		return e
	}
	if state.free() < m.Size+maxBytes+8<<20 {
		return errors.New("Мало места на диске C:")
	}
	tmp, e := os.MkdirTemp(state.base, "stage-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(tmp)
	out, e := os.Create(filepath.Join(tmp, "package"))
	if e != nil {
		return e
	}
	defer out.Close()
	for n := int64(0); n < m.Size; {
		report(fmt.Sprintf("Загрузка %s · %d%%", m.Version, 100*n/m.Size))
		cnt, e := io.CopyN(out, rd, min(512<<10, m.Size-n))
		if e != nil {
			return errors.New("Загрузка прервана")
		}
		n += cnt
	}
	report("Проверка пакета…")
	if _, e = out.Seek(0, 0); e != nil || !hashOK(out, m) {
		return invalid
	}
	files, e := unpack(out, m, tmp)
	if e != nil {
		return e
	}
	files, e = aliases(tmp, files)
	if e != nil {
		return e
	}
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, tmp+"/bin/ct07", "--preview", "o")
	var first bytes.Buffer
	cmd.Stdout = &first
	if cmd.Run() != nil || !bytes.HasPrefix(first.Bytes(), []byte("P6")) {
		return errors.New("Новая оболочка не запустилась")
	}
	if e = idle(); e != nil {
		return e
	}
	report("Установка…")
	if e = state.apply(tmp, files, build{m.Sequence, m.Version}); e != nil {
		return e
	}
	report("!Установлена SymLinux " + m.Version)
	return nil
}
func main() {
	syscall.Umask(0022)
	if len(os.Args) != 2 {
		os.Exit(2)
	}
	if err := run(os.Args[1]); err != nil {
		msg := err.Error()
		if len(msg) > 130 || strings.Contains(msg, "/") {
			msg = "Ошибка чтения или записи"
		}
		report(msg)
		os.Exit(1)
	}
}
