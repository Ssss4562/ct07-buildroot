//go:build pack

package main

import (
	"archive/zip"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/hex"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

func must(err error) {
	if err != nil {
		panic(err)
	}
}
func main() {
	keyPath := "../private/symlinux-ota.ed25519"
	if len(os.Args) == 2 && os.Args[1] == "init" {
		if _, err := os.Stat("verify.key"); !os.IsNotExist(err) {
			panic("public key already exists")
		}
		pub, priv, err := ed25519.GenerateKey(nil)
		must(err)
		f, err := os.OpenFile(keyPath, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
		must(err)
		_, err = f.Write(priv)
		must(err)
		must(f.Close())
		must(os.WriteFile("verify.key", []byte(hex.EncodeToString(pub)+"\n"), 0644))
		return
	}
	if len(os.Args) != 5 {
		panic("pack <seq> <version> <usr tree> <output>")
	}
	seq, err := strconv.Atoi(os.Args[1])
	must(err)
	key, err := os.ReadFile(keyPath)
	must(err)
	pub, err := os.ReadFile("verify.key")
	must(err)
	if len(key) != 64 || hex.EncodeToString(key[32:]) != strings.TrimSpace(string(pub)) {
		panic("signer mismatch")
	}
	root, out := os.Args[3], os.Args[4]
	must(os.MkdirAll(out, 0755))
	f, err := os.CreateTemp(out, ".pack")
	must(err)
	defer os.Remove(f.Name())
	h := sha256.New()
	z := zip.NewWriter(io.MultiWriter(f, h))
	must(filepath.WalkDir(root, func(p string, d os.DirEntry, err error) error {
		if err != nil || d.IsDir() {
			return err
		}
		name, err := filepath.Rel(root, p)
		must(err)
		if !targetRE.MatchString(name) || !d.Type().IsRegular() {
			return invalid
		}
		w, err := z.Create(name)
		must(err)
		src, err := os.Open(p)
		must(err)
		defer src.Close()
		_, err = io.Copy(w, src)
		return err
	}))
	must(z.Close())
	n, err := f.Seek(0, io.SeekCurrent)
	must(err)
	m := manifest{device, seq, os.Args[2], n, fmt.Sprintf("%x", h.Sum(nil))}
	header := signed(m, key)
	_, err = verify(header, ed25519.PublicKey(key[32:]))
	must(err)
	_, err = f.Seek(0, 0)
	must(err)
	pkg, err := os.Create(filepath.Join(out, m.SHA256+".ota"))
	must(err)
	_, err = pkg.Write(header)
	must(err)
	_, err = io.Copy(pkg, f)
	must(err)
	must(f.Close())
	must(pkg.Close())
	must(os.WriteFile(filepath.Join(out, "latest.json"), header, 0644))
	fmt.Printf("%s %s %d bytes\n", m.Version, m.SHA256, n)
}
