// Package matchmaking selects among the registered Bit Titans rooms.
// Every registration denotes one running native instance. A replacement has
// new tickets, grants, sessions and groups, even if it reuses a loopback port.
package matchmaking

import (
	"context"
	"sync"
)

type Room uint8

const (
	Domination Room = iota
	Featured
	Assault
	roomCount
)

type Instance interface {
	comparable
	NameInUse(context.Context, string) (bool, error)
	Population() int
}

type Directory[T Instance] struct {
	mu    sync.RWMutex
	rooms [roomCount]T
}

func (d *Directory[T]) Set(room Room, instance T) {
	d.mu.Lock()
	defer d.mu.Unlock()
	d.rooms[room] = instance
}

// Current is used for status and reconnect, which do not consume a new slot.
func (d *Directory[T]) Current(room Room) T {
	d.mu.RLock()
	defer d.mu.RUnlock()
	return d.rooms[room]
}

// Select only admits new placements to a running, compatible room with
// capacity. The native host still rechecks the seat at redemption.
func (d *Directory[T]) Select(room Room, capacity int) (T, bool) {
	instance := d.Current(room)
	var zero T
	return instance, instance != zero && instance.Population() < capacity
}

// Snapshot the live instances without holding a registry lock across I/O.
// Each has one supervisor, which only withdraws it after confirmed process
// exit. A replacement cannot have any prior ticket or session.
func (d *Directory[T]) NameInUse(ctx context.Context, name string) (bool, error) {
	d.mu.RLock()
	rooms := d.rooms
	d.mu.RUnlock()
	var zero T
	for _, room := range rooms {
		if room == zero {
			continue
		}
		inUse, err := room.NameInUse(ctx, name)
		if err != nil || inUse {
			return inUse, err
		}
	}
	return false, nil
}
