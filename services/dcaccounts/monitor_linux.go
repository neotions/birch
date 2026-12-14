package main

import (
	"os"
	"os/exec"
	"syscall"
	"unsafe"
)

func separateCampaign(cmd *exec.Cmd) {
	cmd.SysProcAttr = &syscall.SysProcAttr{Setpgid: true}
}
func openMonitorFile(path string) (*os.File, error) { return os.Open(path) }
func terminalSize() (int, int) {
	var size struct{ rows, cols, x, y uint16 }
	if _, _, err := syscall.Syscall(syscall.SYS_IOCTL, os.Stdout.Fd(), syscall.TIOCGWINSZ, uintptr(unsafe.Pointer(&size))); err != 0 {
		return 0, 0
	}
	return int(size.cols), int(size.rows)
}
func terminalStart() func() {
	if w, _ := terminalSize(); w == 0 {
		return nil
	}
	return func() {}
}
