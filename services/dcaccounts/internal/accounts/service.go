// Package accounts owns Bit Titans identity and profile operations. Callers
// supply a verified Discord subject at sign-in or a session credential later.
// The service never chooses a destination or opens a game socket.
package accounts

import (
	"context"
	"errors"
	"strings"
	"sync"
)

var (
	ErrInvalidName = errors.New("Choose a 3-16 character pilot name using letters, numbers, - or _. No spaces.")
	ErrNameTaken   = errors.New("That pilot name is taken. Choose another.")
	ErrSignedOut   = errors.New("session-expired")
	ErrChanged     = errors.New("account-changed")
)

type Class struct {
	Name          string
	Kit, Revision int
}

const WeaponCount = 16

type Career struct {
	XP, Ranked, Used int64
	Day              int64
	Guns             [WeaponCount]int64
	Counts           [WeaponCount]int
	Slots            [5]Class
}

type Reservation struct {
	Version int64
	Owner   string
}

// Store is the only writer of the shared profile. Claim/Rename must verify the
// checked reservation version and consume it in the same transaction as the
// change. Rename also reserves the former spelling in that transaction.
// A zero reservation means no prior owner. SaveClass returns the actual
// revision on conflict. Record commits the receipt and XP exactly once.
type Store interface {
	Lookup(ctx context.Context, subject string) (id, name string, err error)
	Reservation(ctx context.Context, key string) (Reservation, error)
	Claim(ctx context.Context, subject, name string, checked Reservation) (id, actual string, err error)
	Rename(ctx context.Context, id, name string, checked Reservation) error
	IssueSession(id string) (string, error)
	Session(token string) (id, name string, err error)
	Logout(token string) error
	ReadCareer(id string) (Career, error)
	SaveClass(id string, index int, slot Class) (Career, error)
	Record(Reward) error
	Close() error
}

type Service struct {
	store Store
	inUse func(context.Context, string) (bool, error)
	// Order retrieval of the display name and registration of an in-flight
	// issue against rename. Never hold this lock while waiting on a room.
	mu      sync.Mutex
	issuing map[string]int
}

func New(store Store, inUse func(context.Context, string) (bool, error)) *Service {
	return &Service{store: store, inUse: inUse, issuing: make(map[string]int)}
}

func ValidName(name string) bool {
	if len(name) < 3 || len(name) > 16 {
		return false
	}
	alnum := false
	for _, c := range name {
		switch {
		case 'a' <= c && c <= 'z', 'A' <= c && c <= 'Z', '0' <= c && c <= '9':
			alnum = true
		case c == '-' || c == '_':
		default:
			return false
		}
	}
	return alnum
}

func (s *Service) check(ctx context.Context, owner, name string) (Reservation, error) {
	if !ValidName(name) {
		return Reservation{}, ErrInvalidName
	}
	key := strings.ToLower(name)
	r, err := s.store.Reservation(ctx, key)
	if err != nil || r.Version == 0 || r.Owner == owner {
		return r, err
	}
	s.mu.Lock()
	pending := s.issuing[key] > 0
	s.mu.Unlock()
	if pending {
		return r, ErrNameTaken
	}
	if s.inUse == nil {
		return r, errors.New("cannot confirm name availability")
	}
	busy, err := s.inUse(ctx, key)
	if err != nil {
		return r, err
	}
	if busy {
		return r, ErrNameTaken
	}
	return r, nil
}

// Lookup never creates a player. Confirmation follows only for a new subject.
func (s *Service) Lookup(ctx context.Context, subject string) (string, string, error) {
	return s.store.Lookup(ctx, subject)
}

func (s *Service) Confirm(ctx context.Context, subject, name string) (string, string, error) {
	id, current, err := s.Lookup(ctx, subject)
	if err != nil || id != "" {
		return id, current, err
	}
	checked, err := s.check(ctx, "", name)
	if err != nil {
		return "", "", err
	}
	return s.store.Claim(ctx, subject, name, checked)
}

func (s *Service) Rename(ctx context.Context, id, name string) error {
	checked, err := s.check(ctx, id, name)
	if err != nil {
		return err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.store.Rename(ctx, id, name, checked)
}

// Issue spans the complete request to the specific native instance, including
// a delayed reply. Afterward, its pending ticket or session pins the name.
func (s *Service) Issue(token, expected string, issue func(string, string) (string, error)) (string, error) {
	s.mu.Lock()
	id, name, err := s.store.Session(token)
	if err != nil {
		s.mu.Unlock()
		return "", err
	}
	if id != expected {
		s.mu.Unlock()
		return "", ErrChanged
	}
	key := strings.ToLower(name)
	s.issuing[key]++
	s.mu.Unlock()
	defer func() {
		s.mu.Lock()
		defer s.mu.Unlock()
		s.issuing[key]--
		if s.issuing[key] == 0 {
			delete(s.issuing, key)
		}
	}()
	return issue(id, name)
}

func (s *Service) IssueSession(id string) (string, error)       { return s.store.IssueSession(id) }
func (s *Service) Session(token string) (string, string, error) { return s.store.Session(token) }
func (s *Service) Logout(token string) error                    { return s.store.Logout(token) }
func (s *Service) ReadCareer(id string) (Career, error)         { return s.store.ReadCareer(id) }
func (s *Service) SaveClass(id string, index int, slot Class) (Career, error) {
	return s.store.SaveClass(id, index, slot)
}
