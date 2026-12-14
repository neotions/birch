//go:build !linux && !windows

package main

import (
	"os"
	"os/exec"
)

func separateCampaign(cmd *exec.Cmd)                {}
func openMonitorFile(path string) (*os.File, error) { return os.Open(path) }
func terminalSize() (int, int)                      { return 0, 0 }
func terminalStart() func()                         { return nil }
