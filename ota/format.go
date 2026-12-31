package main

import (
	"archive/zip"
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

const device = "ct07"
const channel = "https://raw.githubusercontent.com/Ssss4562/ct07-buildroot/ota-ct07/"
const maxBytes = 64 << 20

var invalid = errors.New("Неверный пакет или подпись")
var targetRE = regexp.MustCompile("^(bin/(ct07|ct07-clients|picture|share/(fastfetch|htop)|fastfetch|htop)|share/terminfo/[a-z0-9]/[a-zA-Z0-9+_.-]+|share/licenses/(fastfetch|htop|ncurses)/(LICENSE|COPYING))$")
var versionRE = regexp.MustCompile("^[0-9][0-9A-Za-z.-]{0,22}$")

type manifest struct {
	Device   string
	Sequence int
	Version  string
	Size     int64
	SHA256   string
}
type envelope struct {
	Manifest  manifest
	Signature []byte
}

func signed(m manifest, key ed25519.PrivateKey) []byte {
	b, _ := json.Marshal(m)
	data, _ := json.Marshal(envelope{m, ed25519.Sign(key, b)})
	return append(data, '\n')
}
func verify(data []byte, public ed25519.PublicKey) (manifest, error) {
	var e envelope
	if len(data) > 2048 || json.Unmarshal(data, &e) != nil {
		return manifest{}, invalid
	}
	m := e.Manifest
	b, _ := json.Marshal(m)
	hash, err := hex.DecodeString(m.SHA256)
	if !ed25519.Verify(public, b, e.Signature) || err != nil || len(hash) != 32 || m.Device != device || m.Sequence < 1 || !versionRE.MatchString(m.Version) || m.Size < 1 || m.Size > maxBytes {
		return manifest{}, invalid
	}
	return m, nil
}
func unpack(r io.ReaderAt, m manifest, stage string) ([]string, error) {
	z, err := zip.NewReader(r, m.Size)
	if err != nil || len(z.File) == 0 || len(z.File) > 100 {
		return nil, invalid
	}
	var paths []string
	var total uint64
	seen := map[string]bool{}
	for _, f := range z.File {
		p := f.Name
		if !targetRE.MatchString(p) || p != filepath.Clean(p) || !f.Mode().IsRegular() || seen[p] || f.UncompressedSize64 == 0 || f.UncompressedSize64 > maxBytes {
			return nil, invalid
		}
		total += f.UncompressedSize64
		if total > maxBytes {
			return nil, invalid
		}
		seen[p] = true
		paths = append(paths, p)
		mode := os.FileMode(0644)
		if strings.HasPrefix(p, "bin/") {
			mode = 0755
		}
		dst := filepath.Join(stage, p)
		if err = os.MkdirAll(filepath.Dir(dst), 0755); err != nil {
			return nil, err
		}
		in, err := f.Open()
		if err != nil {
			return nil, err
		}
		out, err := os.OpenFile(dst, os.O_CREATE|os.O_EXCL|os.O_WRONLY, mode)
		if err != nil {
			in.Close()
			return nil, err
		}
		n, err := io.Copy(out, io.LimitReader(in, int64(f.UncompressedSize64)+1))
		in.Close()
		if err == nil {
			err = out.Sync()
		}
		if cl := out.Close(); err != nil || cl != nil || n != int64(f.UncompressedSize64) {
			return nil, invalid
		}
	}
	if !seen["bin/ct07"] {
		return nil, invalid
	}
	return paths, nil
}
func hashOK(r io.Reader, m manifest) bool {
	h := sha256.New()
	n, err := io.Copy(h, io.LimitReader(r, m.Size+1))
	return err == nil && n == m.Size && bytes.Equal([]byte(fmt.Sprintf("%x", h.Sum(nil))), []byte(m.SHA256))
}
