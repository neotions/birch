package main

import (
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"io"
	"math"
	"os"
	"path/filepath"
	"sync"
)

type profile struct {
	Class       uint8
	XP          float32
	Coins       uint32
	Unlocks     uint8
	FeastUntil  uint64
	Layout      uint64
	Skills      uint64
	ReturnUntil uint64
	MatterUntil uint64
	Location    location
}

const strangeMatter = 16
const touchedRail = 32
const turnedRail = 64

// Only the native authority publishes locations. Coordinates are metres at
// the player's feet. The native host checks terrain and hunt access on load.
type location struct {
	Area, Checkpoint                                  uint8
	X, Y, Z, Yaw, Pitch                               float32
	ReturnX, ReturnY, ReturnZ, ReturnYaw, ReturnPitch float32
}

// DCP5 and later use the same pose ordering as the native account pipe.
func (l *location) poseFields() [10]*float32 {
	return [10]*float32{&l.X, &l.Y, &l.Z, &l.Yaw, &l.Pitch,
		&l.ReturnX, &l.ReturnY, &l.ReturnZ, &l.ReturnYaw, &l.ReturnPitch}
}

func (l location) valid() bool {
	if l.Area == 0 {
		return l == (location{})
	}
	validPose := func(x, y, z, yaw, pitch float32) bool {
		return x >= 0 && x < 960 && y >= 0 && y < 192 && z >= 0 && z < 960 &&
			yaw >= -math.MaxFloat32 && yaw <= math.MaxFloat32 && pitch >= -1.58 && pitch <= 1.58
	}
	if !validPose(l.X, l.Y, l.Z, l.Yaw, l.Pitch) {
		return false
	}
	if l.Area == 1 {
		return l.Checkpoint == 0 && l.ReturnX == 0 && l.ReturnY == 0 && l.ReturnZ == 0 &&
			l.ReturnYaw == 0 && l.ReturnPitch == 0
	}
	return l.Area == 2 && l.Checkpoint <= 5 && l.X < 512 && l.Z < 384 &&
		(l.ReturnX != 0 || l.ReturnY != 0 || l.ReturnZ != 0) &&
		validPose(l.ReturnX, l.ReturnY, l.ReturnZ, l.ReturnYaw, l.ReturnPitch)
}

func validProfile(p profile) bool {
	// The native campaign uses one-based discipline IDs and fractional XP.
	// Ordered bounds reject NaN as well as both infinities.
	if p.Layout != 0 {
		var seen uint32
		for i := 0; i < 10; i++ {
			seen |= 1 << ((p.Layout >> (4 * i)) & 15)
		}
		if seen != 1023 || p.Layout>>40 != 0 {
			return false
		}
	}
	for _, shift := range []uint{0, 12, 24} {
		if (p.Skills>>shift)&4095 > 2200 {
			return false
		}
	}
	const latest = 253402300799
	story := p.Unlocks&turnedRail == 0 || (p.Unlocks&touchedRail != 0 && p.Unlocks&strangeMatter != 0)
	const crossedUpfall = 128
	crossing := p.Unlocks&crossedUpfall == 0 || p.Unlocks&strangeMatter != 0
	return p.Skills>>62 == 0 && story && crossing && p.FeastUntil <= latest &&
		p.ReturnUntil <= latest && p.MatterUntil <= latest && (p.MatterUntil == 0 || p.Unlocks&strangeMatter != 0) &&
		p.Class >= 1 && p.Class <= 3 && p.XP >= 0 && p.XP <= 10_000_000 && p.Location.valid()
}

var (
	errProfileInvalid    = errors.New("invalid character or account")
	errProfileCorrupt    = errors.New("character save damaged or unsupported")
	errProfileIO         = errors.New("character save unavailable")
	errProfileRegression = errors.New("character progress cannot decrease")
)

// One account host owns this directory. Serialize the read, XP check and
// commit together, even when several connections finish at the same time.
type profileStore struct {
	dir, clientID string
	mu            sync.Mutex
}

type profileKey [sha256.Size]byte

func (s *profileStore) key(subject string) (profileKey, error) {
	if s.dir == "" || !validDiscordID(s.clientID) || !validDiscordID(subject) {
		return profileKey{}, errProfileInvalid
	}
	return sha256.Sum256([]byte("DangerousCavern/Discord/Profile/v1\x00" + s.clientID + "\x00" + subject)), nil
}

// Two alternating generations let us publish only to a free name on Windows.
// A killed writer may leave the staging file, but never removes the current
// generation. A corrupt committed slot must never be mistaken for a new user.
type profileRecord struct {
	profile
	sequence uint64
}

const (
	profileMagic     = "DCP\x06"
	profilePayloadV5 = 46 + 2 + 10*4          // DCP4 prefix, area, checkpoint, two poses
	profilePayload   = profilePayloadV5 + 2*8 // Two independent UTC travel deadlines.
	profileSize      = profilePayload + sha256.Size
)

func (r profileRecord) encode(key profileKey) [profileSize]byte {
	var data [profileSize]byte
	copy(data[:], profileMagic)
	binary.LittleEndian.PutUint64(data[4:12], r.sequence)
	data[12] = r.Class
	binary.LittleEndian.PutUint32(data[13:17], math.Float32bits(r.XP))
	binary.LittleEndian.PutUint32(data[17:21], r.Coins)
	data[21] = r.Unlocks
	binary.LittleEndian.PutUint64(data[22:30], r.FeastUntil)
	binary.LittleEndian.PutUint64(data[30:38], r.Layout)
	binary.LittleEndian.PutUint64(data[38:46], r.Skills)
	data[46], data[47] = r.Location.Area, r.Location.Checkpoint
	for i, field := range r.Location.poseFields() {
		binary.LittleEndian.PutUint32(data[48+i*4:], math.Float32bits(*field))
	}
	binary.LittleEndian.PutUint64(data[88:96], r.ReturnUntil)
	binary.LittleEndian.PutUint64(data[96:104], r.MatterUntil)
	// Bind each checksum to its account. This detects accidental swaps as
	// well as bit damage; the host remains the trusted writer.
	sum := sha256.Sum256(append(key[:], data[:profilePayload]...))
	copy(data[profilePayload:], sum[:])
	return data
}

func (s *profileStore) path(key profileKey, suffix string) string {
	return filepath.Join(s.dir, hex.EncodeToString(key[:])+suffix)
}

func (s *profileStore) slot(key profileKey, sequence uint64) string {
	if sequence%2 == 1 {
		return s.path(key, ".a")
	}
	return s.path(key, ".b")
}

func readProfileSlot(path string, key profileKey) (profileRecord, error) {
	info, err := os.Lstat(path)
	if errors.Is(err, os.ErrNotExist) {
		return profileRecord{}, nil
	}
	if err != nil {
		return profileRecord{}, errProfileIO
	}
	if !info.Mode().IsRegular() {
		return profileRecord{}, errProfileCorrupt
	}
	// Each generation is checked against its original length, magic and
	// checksum before decoding. Old slots stay in place until normal rotation.
	payload := info.Size() - sha256.Size
	var magic string
	switch payload {
	case 17:
		magic = "DCP\x01"
	case 30:
		magic = "DCP\x02"
	case 38:
		magic = "DCP\x03"
	case 46:
		magic = "DCP\x04"
	case profilePayloadV5:
		magic = "DCP\x05"
	case profilePayload:
		magic = profileMagic
	default:
		return profileRecord{}, errProfileCorrupt
	}
	f, err := os.Open(path)
	if err != nil {
		return profileRecord{}, errProfileIO
	}
	defer f.Close()
	var data [profileSize]byte
	if _, err := io.ReadFull(f, data[:info.Size()]); err != nil {
		return profileRecord{}, errProfileIO
	}
	sum := sha256.Sum256(append(key[:], data[:payload]...))
	if string(data[:4]) != magic || sum != [sha256.Size]byte(data[payload:info.Size()]) {
		return profileRecord{}, errProfileCorrupt
	}
	record := profileRecord{
		profile:  profile{Class: data[12], XP: math.Float32frombits(binary.LittleEndian.Uint32(data[13:17]))},
		sequence: binary.LittleEndian.Uint64(data[4:12]),
	}
	if payload >= 30 {
		record.Coins = binary.LittleEndian.Uint32(data[17:21])
		record.Unlocks = data[21]
		record.FeastUntil = binary.LittleEndian.Uint64(data[22:30])
	}
	if payload >= 38 {
		record.Layout = binary.LittleEndian.Uint64(data[30:38])
	}
	if payload >= 46 {
		record.Skills = binary.LittleEndian.Uint64(data[38:46])
	}
	if payload >= profilePayloadV5 {
		record.Location.Area, record.Location.Checkpoint = data[46], data[47]
		for i, field := range record.Location.poseFields() {
			*field = math.Float32frombits(binary.LittleEndian.Uint32(data[48+i*4:]))
		}
	}
	if payload == profilePayload {
		record.ReturnUntil = binary.LittleEndian.Uint64(data[88:96])
		record.MatterUntil = binary.LittleEndian.Uint64(data[96:104])
	} else if record.Unlocks >= strangeMatter {
		return profileRecord{}, errProfileCorrupt
	}
	if record.sequence == 0 || !validProfile(record.profile) {
		return profileRecord{}, errProfileCorrupt
	}
	return record, nil
}

func (s *profileStore) current(key profileKey) (profileRecord, error) {
	a, err := readProfileSlot(s.slot(key, 1), key)
	if err != nil {
		return profileRecord{}, err
	}
	b, err := readProfileSlot(s.slot(key, 2), key)
	if err != nil {
		return profileRecord{}, err
	}
	if (a.sequence != 0 && a.sequence%2 != 1) || b.sequence%2 != 0 {
		return profileRecord{}, errProfileCorrupt
	}
	if a.sequence < b.sequence {
		a, b = b, a
	}
	if b.sequence != 0 && (a.sequence-b.sequence != 1 || a.XP < b.XP) {
		return profileRecord{}, errProfileCorrupt
	}
	return a, nil
}

func (s *profileStore) load(subject string) (profile, bool, error) {
	key, err := s.key(subject)
	if err != nil {
		return profile{}, false, err
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	record, err := s.current(key)
	return record.profile, record.sequence != 0, err
}

func (s *profileStore) save(subject string, p profile) error {
	key, err := s.key(subject)
	if err != nil || !validProfile(p) {
		return errProfileInvalid
	}
	s.mu.Lock()
	defer s.mu.Unlock()
	previous, err := s.current(key)
	if err != nil {
		return err
	}
	// Preserve earned levels, records and the permanent tool and arrival bits
	// if a stale game process attempts a save at unchanged combat XP.
	for i := uint(0); i < 3; i++ {
		if (previous.Skills>>(i*12))&4095 > (p.Skills>>(i*12))&4095 ||
			(previous.Skills>>(36+i*8))&255 > (p.Skills>>(36+i*8))&255 {
			return errProfileRegression
		}
	}
	if previous.Skills&^p.Skills>>60 != 0 || previous.XP > p.XP || previous.Unlocks&^p.Unlocks != 0 ||
		previous.ReturnUntil > p.ReturnUntil || previous.MatterUntil > p.MatterUntil {
		return errProfileRegression
	}
	if previous.profile == p {
		return nil
	}
	if previous.sequence == math.MaxUint64 || os.MkdirAll(s.dir, 0700) != nil {
		return errProfileIO
	}
	next := profileRecord{profile: p, sequence: previous.sequence + 1}
	// A fixed staging name bounds disk usage even after repeated hard exits.
	pending := s.path(key, ".pending")
	if err := discardOldProfile(pending); err != nil {
		return err
	}
	f, err := os.OpenFile(pending, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		return errProfileIO
	}
	defer os.Remove(pending)
	data := next.encode(key)
	_, err = f.Write(data[:])
	if err == nil {
		err = f.Sync()
	}
	if closeErr := f.Close(); err != nil || closeErr != nil {
		return errProfileIO
	}
	target := s.slot(key, next.sequence)
	if discardOldProfile(target) != nil || os.Rename(pending, target) != nil ||
		syncProfileDirectory(s.dir) != nil {
		return errProfileIO
	}
	return nil
}

func discardOldProfile(path string) error {
	info, err := os.Lstat(path)
	if errors.Is(err, os.ErrNotExist) {
		return nil
	}
	if err != nil || !info.Mode().IsRegular() || os.Remove(path) != nil {
		return errProfileIO
	}
	return nil
}
