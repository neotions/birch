//go:build !windows || !bittitan

package main

func loadSessionRecord([32]byte) string  { return "" }
func saveSession([32]byte, string) error { return errProtocol }
