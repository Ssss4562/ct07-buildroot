//go:build !pack

package main

import (
	"archive/zip"
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/hex"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

func TestSignatureAndPath(t *testing.T) {
	pub, priv, _ := ed25519.GenerateKey(nil)
	for _, p := range []string{"bin/ct07", "../../etc/passwd", "bin/../ct07", "share/terminfo/x/..", "bin/cell", "bin/ct07-update"} {
		var b bytes.Buffer
		zipfile := zip.NewWriter(&b)
		f, _ := zipfile.Create(p)
		fmt.Fprint(f, "new")
		zipfile.Close()
		m := manifest{device, 1, "0.5.0", int64(b.Len()), fmt.Sprintf("%x", sha256.Sum256(b.Bytes()))}
		if _, e := verify(signed(m, priv), pub); e != nil {
			t.Fatal(e)
		}
		if _, e := verify(bytes.ReplaceAll(signed(m, priv), []byte("0.5.0"), []byte("0.6.0")), pub); e == nil {
			t.Fatal("tamper")
		}
		if !hashOK(bytes.NewReader(b.Bytes()), m) || hashOK(bytes.NewReader(b.Bytes()[1:]), m) {
			t.Fatal("digest")
		}
		_, e := unpack(bytes.NewReader(b.Bytes()), m, t.TempDir())
		if (p == "bin/ct07") != (e == nil) {
			t.Fatal(p, e)
		}
		m.Device = "other"
		if _, e := verify(signed(m, priv), pub); e == nil {
			t.Fatal("wrong model")
		}
	}
}
func TestTransaction(t *testing.T) {
	root := t.TempDir()
	s := installation{root + "/usr", root + "/state"}
	os.Mkdir(s.base, 0700)
	os.MkdirAll(s.usr+"/bin", 0755)
	put := func(p, v string) {
		t.Helper()
		os.MkdirAll(filepath.Dir(p), 0755)
		if e := os.WriteFile(p, []byte(v), 0755); e != nil {
			t.Fatal(e)
		}
	}
	put(s.usr+"/bin/ct07", "old")
	put(root+"/data", "unchanged")
	check := func(name string) {
		t.Helper()
		if read(s.usr+"/bin/ct07") != name || read(root+"/data") != "unchanged" {
			t.Fatal(name)
		}
	}
	for _, fail := range []bool{true, false} {
		stage := t.TempDir()
		put(stage+"/bin/picture", "decoder")
		if !fail {
			put(stage+"/bin/ct07", "new")
		}
		e := s.apply(stage, []string{"bin/ct07", "bin/picture"}, build{1, "0.5.0"})
		if fail {
			if e == nil {
				t.Fatal("incomplete accepted")
			}
			check("old")
			continue
		}
		if e != nil {
			t.Fatal(e)
		}
		check("new")
		if e = s.apply(stage, nil, build{1, "0.5.0"}); e == nil {
			t.Fatal("replay")
		}
		if e = s.rollback(); e != nil {
			t.Fatal(e)
		}
		check("old")
		if _, e = os.Stat(s.usr + "/bin/picture"); !os.IsNotExist(e) {
			t.Fatal("new file left after rollback")
		}
		if v, _ := s.current(); v.Seq != 0 {
			t.Fatal(v)
		}
	}
}

// Optional end-to-end test with an actual signed release in a scratch filesystem.
func TestPackage(t *testing.T) {
	path := os.Getenv("SYM_TEST_OTA")
	if path == "" {
		t.Skip("set SYM_TEST_OTA")
	}
	root := t.TempDir()
	s := installation{root + "/usr", root + "/state"}
	if err := os.Mkdir(s.base, 0700); err != nil {
		t.Fatal(err)
	}
	paths := applyTestPackage(t, s, path)
	if runtime.GOARCH == "arm64" {
		buf, err := exec.Command(s.usr+"/bin/ct07", "--preview", "o4UUUo").Output()
		if err != nil || !bytes.HasPrefix(buf, []byte("P6")) {
			t.Fatal("preview", err)
		}
		for _, tool := range []string{"fastfetch", "htop"} {
			if err := exec.Command(s.usr+"/bin/"+tool, "--version").Run(); err != nil {
				t.Fatal(tool, err)
			}
		}
	}
	if err := s.rollback(); err != nil {
		t.Fatal(err)
	}
	for _, p := range paths {
		if _, e := os.Lstat(s.usr + "/" + p); !os.IsNotExist(e) {
			t.Fatal(p)
		}
	}
}

func applyTestPackage(t *testing.T, s installation, path string) []string {
	t.Helper()
	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	head, body, found := bytes.Cut(data, []byte("\n"))
	pub, err := hex.DecodeString(strings.TrimSpace(key))
	if err != nil || !found {
		t.Fatal("header")
	}
	m, err := verify(head, pub)
	if err != nil || !hashOK(bytes.NewReader(body), m) {
		t.Fatal("package")
	}
	stage := t.TempDir()
	paths, err := unpack(bytes.NewReader(body), m, stage)
	if err != nil {
		t.Fatal(err)
	}
	paths, err = aliases(stage, paths)
	if err != nil {
		t.Fatal(err)
	}
	if err = s.apply(stage, paths, build{m.Sequence, m.Version}); err != nil {
		t.Fatal(err)
	}
	return paths
}

// Verify a real in-place update with the previous package and its tool aliases.
func TestSignedUpgrade(t *testing.T) {
	previous, path := os.Getenv("SYM_PREVIOUS_OTA"), os.Getenv("SYM_TEST_OTA")
	if previous == "" || path == "" {
		t.Skip("set SYM_PREVIOUS_OTA and SYM_TEST_OTA")
	}
	root := t.TempDir()
	s := installation{root + "/usr", root + "/state"}
	if err := os.Mkdir(s.base, 0700); err != nil {
		t.Fatal(err)
	}
	original := applyTestPackage(t, s, previous)
	old, err := s.current()
	if err != nil {
		t.Fatal(err)
	}
	files := map[string]os.FileInfo{}
	for _, p := range original {
		st, e := os.Lstat(s.usr + "/" + p)
		if e != nil {
			t.Fatal(e)
		}
		files[p] = st
	}
	installed := applyTestPackage(t, s, path)
	current, err := s.current()
	if err != nil || current.Seq <= old.Seq {
		t.Fatal(current, err)
	}
	t.Logf("%s -> %s (%d files)", old.Version, current.Version, len(installed))
	if err := s.rollback(); err != nil {
		t.Fatal(err)
	}
	if got, err := s.current(); err != nil || got != old {
		t.Fatal(got, err)
	}
	for p, want := range files {
		st, e := os.Lstat(s.usr + "/" + p)
		if e != nil || !os.SameFile(st, want) {
			t.Fatalf("rollback mismatch: %s", p)
		}
	}
	for _, p := range installed {
		if _, ok := files[p]; !ok {
			if _, err := os.Lstat(s.usr + "/" + p); !os.IsNotExist(err) {
				t.Fatal(p)
			}
		}
	}
}
