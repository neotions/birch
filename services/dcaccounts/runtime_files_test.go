//go:build linux || windows

package main

import (
	"errors"
	"os"
	"path/filepath"
	"runtime"
	"testing"
)

func runtimeTestDir(t *testing.T) string {
	t.Helper()
	dir := t.TempDir()
	if runtime.GOOS == "linux" {
		if err := os.Chmod(dir, 0700); err != nil {
			t.Fatal(err)
		}
	}
	return dir
}

func newRuntimeTestFile(t *testing.T, path string) *runtimeFile {
	t.Helper()
	w, err := openRuntimeFile(path)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		if err := w.Close(); err != nil {
			t.Error(err)
		}
	})
	return w
}

func checkRuntimeContents(t *testing.T, path, want string) {
	t.Helper()
	data, err := os.ReadFile(path)
	if err != nil || string(data) != want {
		t.Fatalf("%s has %q, expected %q (read error %v)", path, data, want, err)
	}
}

func TestRuntimeFileAppendAndClose(t *testing.T) {
	for _, name := range []string{"server.log", "trace.jsonl"} {
		path := filepath.Join(runtimeTestDir(t), name)
		for _, line := range []string{"1\n", "2\n"} {
			w := newRuntimeTestFile(t, path)
			if n, err := w.Write([]byte(line)); n != len(line) || err != nil {
				t.Fatalf("append %d bytes: %v", n, err)
			}
			if err := w.Close(); err != nil {
				t.Fatal(err)
			}
			if _, err := w.Write([]byte("3\n")); !errors.Is(err, os.ErrClosed) {
				t.Fatal("closed writer accepted a record")
			}
		}
		checkRuntimeContents(t, path, "1\n2\n")
		if runtime.GOOS == "linux" {
			info, err := os.Stat(path)
			if err != nil || info.Mode().Perm() != 0600 {
				t.Fatal("unexpected file permissions")
			}
		}
	}
}

func TestRuntimeFileKeepsTwoBackupsAndWholeRecords(t *testing.T) {
	dir := runtimeTestDir(t)
	path := filepath.Join(dir, "server.log")
	w := newRuntimeTestFile(t, path)
	if n, err := w.Write(make([]byte, runtimeFileBytes+1)); n != 0 || err == nil {
		t.Fatal("oversize write accepted")
	}
	for _, line := range []string{"initial\n", "first\n", "second\n", "third\n"} {
		if n, err := w.Write([]byte(line)); n != len(line) || err != nil {
			t.Fatalf("write %d bytes: %v", n, err)
		}
		// Model the remaining space without writing 24 MiB in a unit test.
		w.size = runtimeFileBytes - 1
	}
	checkRuntimeContents(t, path, "third\n")
	checkRuntimeContents(t, path+".1", "second\n")
	checkRuntimeContents(t, path+".2", "first\n")
	if files, err := os.ReadDir(dir); err != nil || len(files) != 3 {
		t.Fatal("unbounded generations")
	}
}

func TestRuntimeFileRecognizesExistingSizeAndTornTrace(t *testing.T) {
	dir := runtimeTestDir(t)
	path := filepath.Join(dir, "server.log")
	if err := os.WriteFile(path, nil, 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Truncate(path, runtimeFileBytes-1); err != nil {
		t.Fatal(err)
	}
	w := newRuntimeTestFile(t, path)
	if _, err := w.Write([]byte("\n")); err != nil {
		t.Fatal(err)
	}
	if _, err := w.Write([]byte("next\n")); err != nil {
		t.Fatal(err)
	}
	checkRuntimeContents(t, path, "next\n")
	if info, err := os.Stat(path + ".1"); err != nil || info.Size() != runtimeFileBytes {
		t.Fatal("rotation missed exact byte boundary")
	}
	trace := filepath.Join(dir, "trace.jsonl")
	if err := os.WriteFile(trace, []byte("{"), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := newRuntimeTestFile(t, trace).Write([]byte("{}\n")); err != nil {
		t.Fatal(err)
	}
	checkRuntimeContents(t, trace, "{}\n")
	checkRuntimeContents(t, trace+".1", "{")
}

func TestRuntimeFileRefusesOtherFilesAndLinks(t *testing.T) {
	dir := runtimeTestDir(t)
	private := filepath.Join(dir, "server.ed25519")
	if err := os.WriteFile(private, []byte("untouched"), 0600); err != nil {
		t.Fatal(err)
	}
	reject := func(t *testing.T, path string) {
		t.Helper()
		if w, err := openRuntimeFile(path); err == nil {
			w.Close()
			t.Fatalf("opened %s", path)
		}
	}
	reject(t, private)
	reject(t, filepath.Join(dir, "magic-wand.owner"))
	reject(t, filepath.Join(dir, "absent", "server.log"))
	link := filepath.Join(dir, "trace.jsonl")
	if err := os.Link(private, link); err != nil {
		t.Fatal(err)
	}
	reject(t, link)
	checkRuntimeContents(t, private, "untouched")
	if runtime.GOOS == "linux" {
		path := filepath.Join(dir, "server.log")
		if err := os.WriteFile(path, nil, 0600); err != nil {
			t.Fatal(err)
		}
		if err := os.Chmod(path, 0644); err != nil {
			t.Fatal(err)
		}
		reject(t, path)
		shared := runtimeTestDir(t)
		if err := os.Chmod(shared, 0755); err != nil {
			t.Fatal(err)
		}
		reject(t, filepath.Join(shared, "server.log"))
	}
	t.Run("symlink", func(t *testing.T) {
		path := filepath.Join(runtimeTestDir(t), "server.log")
		if err := os.Symlink(private, path); err != nil {
			if runtime.GOOS == "windows" {
				t.Skip("creating symlinks requires Developer Mode or elevation")
			}
			t.Fatal(err)
		}
		reject(t, path)
	})
}

func TestRuntimeFileRotationFailureLeavesCurrentIntact(t *testing.T) {
	path := filepath.Join(runtimeTestDir(t), "trace.jsonl")
	w := newRuntimeTestFile(t, path)
	if _, err := w.Write([]byte("{}\n")); err != nil {
		t.Fatal(err)
	}
	w.size = runtimeFileBytes
	if err := os.Mkdir(path+".1", 0700); err != nil {
		t.Fatal(err)
	}
	if n, err := w.Write([]byte("true\n")); n != 0 || err == nil {
		t.Fatal("wrote through failed rotation")
	}
	checkRuntimeContents(t, path, "{}\n")
}

func TestRuntimeFileRefusesLinkedBackup(t *testing.T) {
	dir := runtimeTestDir(t)
	path := filepath.Join(dir, "server.log")
	private := filepath.Join(dir, "profile")
	if err := os.WriteFile(private, []byte("private"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Link(private, path+".2"); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path+".1", []byte("previous\n"), 0600); err != nil {
		t.Fatal(err)
	}
	w := newRuntimeTestFile(t, path)
	w.size = runtimeFileBytes
	if n, err := w.Write([]byte("next\n")); n != 0 || !errors.Is(err, errRuntimeFile) {
		t.Fatal("rotated through a linked backup")
	}
	checkRuntimeContents(t, path, "")
	checkRuntimeContents(t, path+".1", "previous\n")
	checkRuntimeContents(t, path+".2", "private")
	checkRuntimeContents(t, private, "private")
}
