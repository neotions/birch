package main

import (
	"errors"
	"os"
	"path/filepath"
	"syscall"
)

const nativeHostExecutable = gameExecutable + "_host"

func lockProfileDir(path string) (func(), error) {
	if path == "" || os.MkdirAll(path, 0700) != nil {
		return nil, errors.New("Could not open the private account directory.")
	}
	fd, err := syscall.Open(filepath.Join(path, ".campaign.lock"),
		syscall.O_RDWR|syscall.O_CREAT|syscall.O_NOFOLLOW|syscall.O_CLOEXEC, 0600)
	if err != nil {
		return nil, errors.New("Could not open the private account lock.")
	}
	if err := syscall.Flock(fd, syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		syscall.Close(fd)
		return nil, errors.New("Another campaign owns the private account directory.")
	}
	// Keep the lock inode in place after closing it. Unlinking would let
	// concurrent processes lock separate inodes for the same directory.
	return func() { syscall.Close(fd) }, nil
}

func syncProfileDirectory(path string) error {
	directory, err := os.Open(path)
	if err != nil {
		return err
	}
	defer directory.Close()
	return directory.Sync()
}
