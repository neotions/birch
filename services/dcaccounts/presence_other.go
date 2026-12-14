//go:build !windows

package main

import (
	"context"
	"io"
)

func runPresence(context.Context, io.Reader) {}
