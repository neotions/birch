//go:build !linux && !windows

package main

import "os"

const runtimeOpenFlags = 0

// As with the private account lock, only support the two dedicated host targets.
func privateRuntimeHandle(*os.File, os.FileInfo) bool { return false }
