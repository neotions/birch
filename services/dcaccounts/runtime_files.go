package main

import (
	"errors"
	"os"
	"path/filepath"
	"runtime"
)

const runtimeFileBytes = 8 << 20

var errRuntimeFile = errors.New("expected a private, regular server log or trace file")

// The diagnostics worker owns this writer. One Write is one complete record.
// Rotation and all filesystem checks happen outside the campaign pipe reader.
type runtimeFile struct {
	path string
	file *os.File
	size int64
}

func openRuntimeFile(path string) (*runtimeFile, error) {
	switch filepath.Base(path) {
	case "server.log", "trace.jsonl":
	default:
		return nil, errRuntimeFile
	}
	dir, err := os.Lstat(filepath.Dir(path))
	if err != nil || !dir.IsDir() || (runtime.GOOS != "windows" && dir.Mode().Perm()&0077 != 0) {
		return nil, errRuntimeFile
	}
	w := &runtimeFile{path: path}
	if err := w.open(); err != nil {
		return nil, err
	}
	return w, nil
}

func runtimeFileInfo(file *os.File, before os.FileInfo) (os.FileInfo, error) {
	info, err := file.Stat()
	if err != nil || !info.Mode().IsRegular() || info.Size() > runtimeFileBytes ||
		(before != nil && !os.SameFile(before, info)) || !privateRuntimeHandle(file, info) {
		return nil, errRuntimeFile
	}
	return info, nil
}

// Create a new file exclusively or validate an existing file by its opened
// handle before writing anything.
func (w *runtimeFile) open() error {
	before, err := os.Lstat(w.path)
	flags := os.O_RDWR | os.O_APPEND | runtimeOpenFlags
	if errors.Is(err, os.ErrNotExist) {
		flags |= os.O_CREATE | os.O_EXCL
	} else if err != nil || !before.Mode().IsRegular() {
		return errRuntimeFile
	}
	file, err := os.OpenFile(w.path, flags, 0600)
	if err != nil {
		return err
	}
	info, err := runtimeFileInfo(file, before)
	if err != nil {
		file.Close()
		return err
	}
	w.size = info.Size()
	if w.size != 0 && filepath.Base(w.path) == "trace.jsonl" {
		var last [1]byte
		if _, err := file.ReadAt(last[:], w.size-1); err != nil {
			file.Close()
			return err
		}
		if last[0] != '\n' {
			// Preserve a torn final record in the previous generation.
			w.size = runtimeFileBytes
		}
	}
	w.file = file
	return nil
}

func (w *runtimeFile) rotate() error {
	// Check all three names before renaming even the oldest generation.
	current, err := os.Lstat(w.path)
	if err != nil || !current.Mode().IsRegular() {
		return errRuntimeFile
	}
	if _, err := runtimeFileInfo(w.file, current); err != nil {
		return err
	}
	first, second := w.path+".1", w.path+".2"
	for _, path := range []string{first, second} {
		info, err := os.Lstat(path)
		if errors.Is(err, os.ErrNotExist) {
			continue
		}
		if err != nil || !info.Mode().IsRegular() {
			return errRuntimeFile
		}
		backup, err := os.OpenFile(path, os.O_RDONLY|runtimeOpenFlags, 0)
		if err != nil {
			return err
		}
		_, err = runtimeFileInfo(backup, info)
		backup.Close()
		if err != nil {
			return err
		}
	}
	// Windows requires closing our handle before renaming the live file.
	if err := w.Close(); err != nil {
		return err
	}
	if err := os.Rename(first, second); err != nil && !errors.Is(err, os.ErrNotExist) {
		return err
	}
	if err := os.Rename(w.path, first); err != nil {
		return err
	}
	return w.open()
}

func (w *runtimeFile) Write(p []byte) (int, error) {
	if w.file == nil {
		return 0, os.ErrClosed
	}
	if len(p) > runtimeFileBytes {
		return 0, errors.New("server diagnostic record exceeds the file size limit")
	}
	if int64(len(p)) > runtimeFileBytes-w.size {
		if err := w.rotate(); err != nil {
			return 0, err
		}
	}
	n, err := w.file.Write(p)
	w.size += int64(n)
	return n, err
}

func (w *runtimeFile) Close() error {
	if w.file == nil {
		return nil
	}
	err := w.file.Close()
	w.file = nil
	return err
}
