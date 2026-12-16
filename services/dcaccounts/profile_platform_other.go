//go:build !linux && !windows

package main

import "errors"

const nativeHostExecutable = gameExecutable + "_host"

func lockProfileDir(string) (func(), error) {
	return nil, errors.New("The native campaign host supports Windows and Linux.")
}

func syncProfileDirectory(string) error { return nil }
