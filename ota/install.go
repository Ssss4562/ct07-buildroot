//go:build !pack

package main

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"syscall"
)

type build struct {
	Seq     int
	Version string
}
type snapshot struct {
	Before build
	Paths  []string
	Absent map[string]bool
}
type installation struct{ usr, base string }

func (s installation) path(n string) string { return filepath.Join(s.base, n) }
func syncDir(p string) error {
	f, e := os.Open(p)
	if e != nil {
		return e
	}
	defer f.Close()
	return f.Sync()
}
func atomic(path string, data []byte) error {
	f, e := os.CreateTemp(filepath.Dir(path), ".write-")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	_, e = f.Write(data)
	if e == nil {
		e = f.Sync()
	}
	ce := f.Close()
	if e != nil {
		return e
	}
	if ce != nil {
		return ce
	}
	if e = os.Rename(f.Name(), path); e != nil {
		return e
	}
	return syncDir(filepath.Dir(path))
}
func (s installation) current() (build, error) {
	b, e := os.ReadFile(s.path("version"))
	var v build
	if os.IsNotExist(e) {
		return build{0, "0.4.0"}, nil
	}
	if e != nil {
		return v, e
	}
	if n, _ := fmt.Sscan(string(b), &v.Seq, &v.Version); n != 2 || v.Seq < 0 || !versionRE.MatchString(v.Version) {
		return v, invalid
	}
	return v, nil
}
func (s installation) set(v build) error {
	return atomic(s.path("version"), []byte(fmt.Sprintf("%d %s\n", v.Seq, v.Version)))
}
func (s installation) dest(name string) (string, error) {
	if !targetRE.MatchString(name) || name != filepath.Clean(name) {
		return "", invalid
	}
	path := filepath.Join(s.usr, name)
	for p := filepath.Dir(path); p != s.usr; p = filepath.Dir(p) {
		st, e := os.Lstat(p)
		if os.IsNotExist(e) {
			continue
		}
		if e != nil || !st.IsDir() {
			return "", invalid
		}
	}
	return path, nil
}
func (s installation) restore(folder string) error {
	dir := s.path(folder)
	b, e := os.ReadFile(filepath.Join(dir, "index"))
	if e != nil {
		return e
	}
	var snap snapshot
	if json.Unmarshal(b, &snap) != nil || len(snap.Paths) == 0 {
		return invalid
	}
	for _, p := range snap.Paths {
		dst, e := s.dest(p)
		if e != nil {
			return e
		}
		if snap.Absent[p] {
			if e = os.Remove(dst); e != nil && !os.IsNotExist(e) {
				return e
			}
		} else {
			tmp := s.path("restore.tmp")
			os.Remove(tmp)
			if e = os.Link(filepath.Join(dir, p), tmp); e != nil {
				return e
			}
			if e = os.Rename(tmp, dst); e != nil {
				return e
			}
			os.Remove(tmp) // rename may be a no-op for two links to the same inode.
		}
	}
	syscall.Sync()
	return s.set(snap.Before)
}
func (s installation) recover() error {
	if _, e := os.Stat(s.path("pending")); os.IsNotExist(e) {
		return nil
	}
	if e := s.restore("pending"); e != nil {
		return e
	}
	return s.discard("pending")
}
func (s installation) discard(name string) error {
	if e := os.Rename(s.path(name), s.path("discard")); e != nil {
		return e
	}
	return os.RemoveAll(s.path("discard"))
}

// Persist the full undo log before changing a single live inode. Hard links
// keep the running programs usable until the UI returns to the home screen.
func (s installation) apply(stage string, paths []string, v build) (err error) {
	cur, err := s.current()
	if err != nil {
		return err
	}
	if v.Seq <= cur.Seq {
		return fmt.Errorf("Версия уже установлена")
	}
	sort.SliceStable(paths, func(i, j int) bool { return paths[i] != "bin/ct07" && paths[j] == "bin/ct07" })
	snap := snapshot{cur, paths, make(map[string]bool)}
	tmp, err := os.MkdirTemp(s.base, "undo-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(tmp)
	for _, p := range paths {
		dst, e := s.dest(p)
		if e != nil {
			return e
		}
		st, e := os.Lstat(dst)
		if os.IsNotExist(e) {
			snap.Absent[p] = true
			continue
		}
		if e != nil || (!st.Mode().IsRegular() && !(st.Mode()&os.ModeSymlink != 0 && (p == "bin/fastfetch" || p == "bin/htop"))) {
			return invalid
		}
		backup := filepath.Join(tmp, p)
		if e = os.MkdirAll(filepath.Dir(backup), 0700); e != nil {
			return e
		}
		if e = os.Link(dst, backup); e != nil {
			return e
		}
	}
	b, _ := json.Marshal(snap)
	if err = atomic(filepath.Join(tmp, "index"), b); err != nil {
		return err
	}
	if err = os.Rename(tmp, s.path("pending")); err != nil {
		return err
	}
	syscall.Sync()
	defer func() {
		if err != nil {
			if e := s.recover(); e != nil {
				err = fmt.Errorf("Нужен откат обновления")
			}
		}
	}()
	for _, p := range paths {
		dst := filepath.Join(s.usr, p)
		if err = os.MkdirAll(filepath.Dir(dst), 0755); err != nil {
			return err
		}
		if err = os.Rename(filepath.Join(stage, p), dst); err != nil {
			return err
		}
	}
	syscall.Sync()
	if err = s.set(v); err != nil {
		return err
	}
	if err = os.RemoveAll(s.path("previous")); err != nil {
		return err
	}
	if err = os.Rename(s.path("pending"), s.path("previous")); err != nil {
		return err
	}
	return syncDir(s.base)
}
func (s installation) rollback() error {
	if _, err := os.Stat(s.path("previous/index")); err != nil {
		return fmt.Errorf("Нет предыдущей версии")
	}
	if err := os.Rename(s.path("previous"), s.path("pending")); err != nil {
		return err
	}
	if err := syncDir(s.base); err != nil {
		return err
	}
	return s.recover()
}
func (s installation) free() int64 {
	var fs syscall.Statfs_t
	if syscall.Statfs(s.base, &fs) != nil {
		return 0
	}
	return int64(fs.Bavail) * int64(fs.Bsize)
}
func aliases(stage string, paths []string) ([]string, error) {
	for _, p := range paths {
		if !strings.HasPrefix(p, "bin/share/") {
			continue
		}
		name := "bin/" + filepath.Base(p)
		if e := os.Symlink("share/"+filepath.Base(p), filepath.Join(stage, name)); e != nil {
			return nil, e
		}
		paths = append(paths, name)
	}
	return paths, nil
}
