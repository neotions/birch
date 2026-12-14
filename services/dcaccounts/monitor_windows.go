package main

import (
	"os"
	"os/exec"
	"syscall"
	"unsafe"
)

// Let the supervisor receive console interrupts and issue STOP over stdin.
// The native process must stay alive until its last progress update is saved.
func separateCampaign(cmd *exec.Cmd) {
	cmd.SysProcAttr = &syscall.SysProcAttr{CreationFlags: syscall.CREATE_NEW_PROCESS_GROUP}
}

func openMonitorFile(path string) (*os.File, error) {
	name, err := syscall.UTF16PtrFromString(path)
	if err != nil {
		return nil, err
	}
	h, err := syscall.CreateFile(name, syscall.GENERIC_READ, syscall.FILE_SHARE_READ|syscall.FILE_SHARE_WRITE|syscall.FILE_SHARE_DELETE, nil, syscall.OPEN_EXISTING, syscall.FILE_ATTRIBUTE_NORMAL, 0)
	if err != nil {
		return nil, err
	}
	return os.NewFile(uintptr(h), path), nil
}

var kernelConsole = syscall.NewLazyDLL("kernel32.dll")
var consoleInfo = kernelConsole.NewProc("GetConsoleScreenBufferInfo")
var consoleMode = kernelConsole.NewProc("SetConsoleMode")

func terminalSize() (int, int) {
	// CONSOLE_SCREEN_BUFFER_INFO, including the visible window rectangle.
	var info struct {
		X, Y, CursorX, CursorY               int16
		Attr                                 uint16
		Left, Top, Right, Bottom, MaxX, MaxY int16
	}
	if ok, _, _ := consoleInfo.Call(os.Stdout.Fd(), uintptr(unsafe.Pointer(&info))); ok == 0 {
		return 0, 0
	}
	return int(info.Right-info.Left) + 1, int(info.Bottom-info.Top) + 1
}
func terminalStart() func() {
	h := os.Stdout.Fd()
	var mode uint32
	if syscall.GetConsoleMode(syscall.Handle(h), &mode) != nil {
		return nil
	}
	if ok, _, _ := consoleMode.Call(h, uintptr(mode|4)); ok == 0 {
		return nil
	}
	return func() { consoleMode.Call(h, uintptr(mode)) }
}
