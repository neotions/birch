package main

import (
	"os"
	"syscall"
)

const runtimeOpenFlags = syscall.O_NOFOLLOW | syscall.O_NONBLOCK

func privateRuntimeHandle(_ *os.File, info os.FileInfo) bool {
	st, ok := info.Sys().(*syscall.Stat_t)
	return ok && st.Nlink == 1 && info.Mode().Perm()&0077 == 0
}
