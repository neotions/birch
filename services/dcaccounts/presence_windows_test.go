package main

import (
	"os"
	"syscall"
	"testing"
	"time"
	"unsafe"
)

// Exercise the actual Windows file flags, duplex I/O, and cancellation on
// an isolated pipe name. No test opens a real Discord endpoint.
func TestPresenceWindowsPipe(t *testing.T) {
	path := "\\\\?\\pipe\\dc-presence-test-" + randomString(12)
	name, err := syscall.UTF16PtrFromString(path)
	if err != nil {
		t.Fatal(err)
	}
	const duplex, rejectRemote = 3, 8
	create := syscall.NewLazyDLL("kernel32.dll").NewProc("CreateNamedPipeW")
	handle, _, err := create.Call(uintptr(unsafe.Pointer(name)), duplex, rejectRemote, 1, 4096, 4096, 0, 0)
	if syscall.Handle(handle) == syscall.InvalidHandle {
		t.Fatal(err)
	}
	server := os.NewFile(handle, path)
	defer server.Close()
	client := openPresencePipe(path)
	if client == nil {
		t.Fatal("could not open test pipe")
	}
	defer client.Close()
	done := make(chan error, 1)
	go func() {
		_, err := readRPC(client)
		done <- err
	}()
	if err := sendRPC(client, rpcFrame, []byte("{}")); err != nil {
		t.Fatal(err)
	}
	packet, err := readRPC(server)
	if err != nil || packet.op != rpcFrame || string(packet.body) != "{}" {
		t.Fatalf("wrong packet %v: %v", packet, err)
	}
	client.Close()
	select {
	case err := <-done:
		if err == nil {
			t.Fatal("read succeeded after disconnect")
		}
	case <-time.After(time.Second):
		t.Fatal("pipe reader stuck")
	}
}
