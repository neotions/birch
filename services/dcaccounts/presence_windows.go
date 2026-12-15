package main

import (
	"context"
	"io"
	"os"
	"strconv"
	"syscall"
	"time"
)

// Each game owns one helper through stdin. Only its parent can be the
// process represented in the local Discord client.
func runPresence(ctx context.Context, input io.Reader) {
	shareActivity(ctx, input, os.Getppid(), openDiscord, 10*time.Second, 4*time.Second, func(enabled bool) {
		if enabled {
			_, _ = io.WriteString(os.Stdout, "REALM 1\n")
		} else {
			_, _ = io.WriteString(os.Stdout, "REALM 0\n")
		}
	})
}

func openDiscord() presencePipe {
	for i := range 10 {
		if pipe := openPresencePipe("\\\\?\\pipe\\discord-ipc-" + strconv.Itoa(i)); pipe != nil {
			return pipe
		}
	}
	return nil
}

func openPresencePipe(path string) presencePipe {
	name, _ := syscall.UTF16PtrFromString(path)
	// Local IPC only. Use anonymous impersonation level and overlapped
	// I/O so an unresponsive peer cannot pin our reader on shutdown.
	const securitySQOSPresent = 0x00100000
	handle, err := syscall.CreateFile(name, syscall.GENERIC_READ|syscall.GENERIC_WRITE,
		0, nil, syscall.OPEN_EXISTING, syscall.FILE_FLAG_OVERLAPPED|securitySQOSPresent, 0)
	if err != nil {
		return nil
	}
	return os.NewFile(uintptr(handle), path)
}
