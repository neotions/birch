//go:build windows && bittitan

package main

import (
	"fmt"
	"golang.org/x/sys/windows"
	"os"
	"path/filepath"
	"unsafe"
)

func sessionFile(pin [32]byte) string {
	dir, err := os.UserConfigDir()
	if err != nil {
		return ""
	}
	return filepath.Join(dir, "Birch", "BitTitan", fmt.Sprintf("session-%x.bin", pin))
}
func protectedBytes(data []byte, protect bool) ([]byte, error) {
	if len(data) == 0 || len(data) > 4096 {
		return nil, errProtocol
	}
	in := windows.DataBlob{Size: uint32(len(data)), Data: &data[0]}
	var out windows.DataBlob
	var err error
	if protect {
		err = windows.CryptProtectData(&in, nil, nil, 0, nil, 1, &out)
	} else {
		err = windows.CryptUnprotectData(&in, nil, nil, 0, nil, 1, &out)
	}
	if err != nil {
		return nil, err
	}
	defer windows.LocalFree(windows.Handle(unsafe.Pointer(out.Data)))
	return append([]byte(nil), unsafe.Slice(out.Data, out.Size)...), nil
}
func loadSessionRecord(pin [32]byte) string {
	path := sessionFile(pin)
	info, err := os.Stat(path)
	if err != nil || info.Size() > 4096 {
		return ""
	}
	data, err := os.ReadFile(path)
	if err != nil {
		return ""
	}
	plain, err := protectedBytes(data, false)
	if err != nil {
		return ""
	}
	return string(plain)
}
func saveSession(pin [32]byte, record string) error {
	path := sessionFile(pin)
	if path == "" {
		return errProtocol
	}
	if record == "" {
		return os.Remove(path)
	}
	data, err := protectedBytes([]byte(record), true)
	if err != nil {
		return err
	}
	if err = os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	// Publish the verified owner, token and avatar together. A canceled
	// helper or failed write must never expose half of a session record.
	f, err := os.CreateTemp(filepath.Dir(path), ".session-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(data); err != nil {
		f.Close()
		return err
	}
	if err = f.Close(); err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}
