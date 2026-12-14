package main

import (
	"os"
	"syscall"
)

const runtimeOpenFlags = syscall.FILE_FLAG_OPEN_REPARSE_POINT

// Windows inherits the private directory ACL. File mode bits do not express it.
func privateRuntimeHandle(file *os.File, _ os.FileInfo) bool {
	var info syscall.ByHandleFileInformation
	return syscall.GetFileInformationByHandle(syscall.Handle(file.Fd()), &info) == nil &&
		info.NumberOfLinks == 1 && info.FileAttributes&syscall.FILE_ATTRIBUTE_REPARSE_POINT == 0
}
