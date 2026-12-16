package main

import (
	"errors"
	"os"
	"path/filepath"
	"syscall"
)

const nativeHostExecutable = gameExecutable + "_host.exe"

func lockProfileDir(path string) (func(), error) {
	if path == "" || os.MkdirAll(path, 0700) != nil {
		return nil, errors.New("Could not open the private account directory.")
	}
	name, err := syscall.UTF16PtrFromString(filepath.Join(path, ".campaign.lock"))
	if err != nil {
		return nil, errors.New("Could not open the private account lock.")
	}
	handle, err := syscall.CreateFile(name, syscall.GENERIC_WRITE, 0, nil,
		syscall.OPEN_ALWAYS, syscall.FILE_ATTRIBUTE_NORMAL|syscall.FILE_FLAG_OPEN_REPARSE_POINT, 0)
	if err != nil {
		return nil, errors.New("Could not exclusively lock the private account directory.")
	}
	return func() { syscall.CloseHandle(handle) }, nil
}

// Windows retains the previous rotating generation and syncs the new file
// before publishing it. Sync on a directory is not supported by this API.
func syncProfileDirectory(string) error { return nil }
