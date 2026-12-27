//go:build bittitan

package main

import (
	"crypto/sha256"
	"database/sql"
	"encoding/json"
	"errors"
	"fmt"
	"strconv"
	"strings"
	"time"
)

// XP is stored in quarters so 25% awards never depend on batch boundaries.
const dailyLimit = 3000 * 4

var actionXP = [...]int64{200, 100, 250, 25, 500, 1000}
var milestones = [...]int{10, 25, 50, 100, 250, 500}
var vehicleMilestones = [...]int{2, 5, 10, 20, 50, 100}
var bonuses = [...]int64{2400, 2400, 3600, 4800, 12000, 24000}

type classSlot struct {
	Name          string
	Kit, Revision int
}
type career struct {
	XP, Ranked, Used int64
	Day              int64
	Guns             [15]int64
	Counts           [15]int
	Slots            [5]classSlot
}

func initCareer(tx *sql.Tx) error {
	_, err := tx.Exec(`CREATE TABLE IF NOT EXISTS careers(account INTEGER PRIMARY KEY REFERENCES accounts(id),state TEXT NOT NULL);
 CREATE TABLE IF NOT EXISTS reward_receipts(account INTEGER, receipt TEXT, PRIMARY KEY(account,receipt));
 CREATE TABLE IF NOT EXISTS pending_official(account INTEGER,receipt TEXT,gun INTEGER,kind INTEGER,PRIMARY KEY(account,receipt));
 CREATE TABLE IF NOT EXISTS game_sessions(hash BLOB PRIMARY KEY, account INTEGER REFERENCES accounts(id),expires INTEGER);
 CREATE TABLE IF NOT EXISTS ai_rounds(id TEXT PRIMARY KEY,account INTEGER,expires INTEGER);`)
	return err
}
func (s *identityStore) change(account string, now time.Time, mutate func(*sql.Tx, *career) error) (career, error) {
	var c career
	tx, err := s.db.Begin()
	if err != nil {
		return c, err
	}
	defer tx.Rollback()
	var payload []byte
	err = tx.QueryRow("SELECT state FROM accounts LEFT JOIN careers ON accounts.id=careers.account WHERE accounts.id=?", account).Scan(&payload)
	if err != nil {
		return c, err
	}
	if len(payload) > 0 {
		if err = json.Unmarshal(payload, &c); err != nil {
			return c, err
		}
	} else {
		for i := range c.Slots {
			c.Slots[i] = classSlot{fmt.Sprintf("Custom Class %d", i+1), 5, 0}
		}
	}
	day := now.Unix() / 86400
	if day > c.Day {
		c.Day = day
		c.Used = 0
	}
	if mutate == nil {
		return c, nil
	}
	if err = mutate(tx, &c); err != nil {
		return c, err
	}
	data, err := json.Marshal(c)
	if err != nil {
		return c, err
	}
	if _, err = tx.Exec("INSERT INTO careers VALUES(?,?) ON CONFLICT(account) DO UPDATE SET state=excluded.state", account, string(data)); err != nil {
		return c, err
	}
	return c, tx.Commit()
}
func (c *career) award(gun, kind int, ai bool) error {
	if gun < -1 || gun >= len(c.Guns) || kind < 0 || kind >= len(actionXP) {
		return errProtocol
	}
	xp := actionXP[kind]
	if ai {
		xp = min(xp, dailyLimit-c.Used)
		c.Used += xp
	} else {
		xp *= 4
	}
	c.XP += xp
	if gun >= 0 && kind >= 1 && kind <= 3 {
		c.Guns[gun] += xp
		anti := gun == 5 || gun == 6 || gun == 8 || gun == 11
		if !ai && ((anti && kind == 2) || (!anti && kind == 1)) {
			c.Counts[gun]++
			targets := milestones
			if anti {
				targets = vehicleMilestones
			}
			for i, n := range targets {
				if c.Counts[gun] == n {
					bonus := bonuses[i] * 4
					c.XP += bonus
					c.Ranked += bonus
				}
			}
		}
	}
	if !ai {
		c.Ranked += xp
	}
	return nil
}
func (s *identityStore) reward(account, receipt string, gun, kind int, aiRound string, now time.Time) (career, error) {
	return s.change(account, now, func(tx *sql.Tx, c *career) error {
		if aiRound != "" {
			var valid int
			if err := tx.QueryRow("SELECT 1 FROM ai_rounds WHERE id=? AND account=? AND expires>?", aiRound, account, now.Unix()).Scan(&valid); err != nil {
				return err
			}
		}
		res, err := tx.Exec("INSERT OR IGNORE INTO reward_receipts VALUES(?,?)", account, receipt)
		if err != nil {
			return err
		}
		count, err := res.RowsAffected()
		if err != nil || count == 0 {
			return err
		}
		return c.award(gun, kind, aiRound != "")
	})
}
func (s *identityStore) official(instance, line string) error {
	fields := strings.Fields(line)
	if len(fields) != 5 {
		return errProtocol
	}
	var v [5]int
	for i, f := range fields {
		n, err := strconv.Atoi(f)
		if err != nil {
			return errProtocol
		}
		v[i] = n
	}
	if v[0] <= 0 || v[1] < 0 || v[2] <= 0 {
		return errProtocol
	}
	if v[3] < -1 || v[3] >= 15 || v[4] < 0 || v[4] >= len(actionXP) {
		return errProtocol
	}
	receipt := instance + "/" + fields[1] + "/" + fields[2]
	if _, err := s.db.Exec("INSERT OR IGNORE INTO pending_official VALUES(?,?,?,?)", fields[0], receipt, v[3], v[4]); err != nil {
		return err
	}
	return s.settle(fields[0], receipt, v[3], v[4])
}

// A crash between the award and cleanup replays the same receipt.
func (s *identityStore) settle(account, receipt string, gun, kind int) error {
	if _, err := s.reward(account, receipt, gun, kind, "", time.Now()); err != nil {
		return err
	}
	_, err := s.db.Exec("DELETE FROM pending_official WHERE account=? AND receipt=?", account, receipt)
	return err
}

func (s *identityStore) recoverAwards() error {
	for {
		var id, receipt string
		var gun, kind int
		err := s.db.QueryRow("SELECT account,receipt,gun,kind FROM pending_official ORDER BY rowid LIMIT 1").Scan(&id, &receipt, &gun, &kind)
		if errors.Is(err, sql.ErrNoRows) {
			return nil
		}
		if err != nil {
			return err
		}
		if err = s.settle(id, receipt, gun, kind); err != nil {
			return err
		}
	}
}
func (s *identityStore) issueSession(id string) (string, error) {
	token := randomString(32)
	hash := sha256.Sum256([]byte(token))
	_, err := s.db.Exec("INSERT INTO game_sessions VALUES(?,?,?)", hash[:], id, time.Now().Add(30*24*time.Hour).Unix())
	return token, err
}
func (s *identityStore) session(token string) (id, name string, err error) {
	hash := sha256.Sum256([]byte(token))
	err = s.db.QueryRow("SELECT a.id,a.username FROM game_sessions g JOIN accounts a ON g.account=a.id WHERE hash=? AND expires>?", hash[:], time.Now().Unix()).Scan(&id, &name)
	return
}
func validKit(kit int) bool {
	// Each hero has three original 160-code blocks and one appended sticky block.
	if kit < 0 || kit >= 6*4*160 {
		return false
	}
	p, a := (kit%160)/10, kit%10
	return (p <= 4 || p == 7 || p == 10 || p >= 12 && p <= 14) && (a == 5 || a == 6 || a == 8 || a == 9)
}
func (s *identityStore) profile(token, request string) string {
	id, name, err := s.session(token)
	if err != nil {
		return "SIGNEDOUT"
	}
	if rest, ok := strings.CutPrefix(request, "ACCOUNT "); ok {
		owner, action, found := strings.Cut(rest, " ")
		if !found || owner != id {
			return "CHANGED"
		}
		request = action
	}
	now := time.Now()
	if request == "LOGOUT" {
		hash := sha256.Sum256([]byte(token))
		if _, err = s.db.Exec("DELETE FROM game_sessions WHERE hash=?", hash[:]); err != nil {
			return "ERROR"
		}
		return "SIGNEDOUT"
	}
	if request == "ROUND" {
		round := randomString(18)
		_, err = s.db.Exec("INSERT INTO ai_rounds VALUES(?,?,?)", round, id, now.Add(3*time.Hour).Unix())
		if err != nil {
			return "ERROR"
		}
		return "ROUND " + round
	}
	var c career
	switch {
	case request == "GET":
		c, err = s.change(id, now, nil)
	case strings.HasPrefix(request, "SAVE "):
		parts := strings.SplitN(request, " ", 5)
		if len(parts) != 5 {
			return "ERROR"
		}
		i, e := strconv.Atoi(parts[1])
		rev, f := strconv.Atoi(parts[2])
		kit, g := strconv.Atoi(parts[3])
		if e != nil || f != nil || g != nil || i < 0 || i >= 5 || !validKit(kit) || !validName(parts[4]) {
			return "ERROR"
		}
		c, err = s.change(id, now, func(tx *sql.Tx, c *career) error {
			if c.Slots[i].Revision == rev {
				c.Slots[i] = classSlot{parts[4], kit, rev + 1}
			}
			return nil
		})
	case strings.HasPrefix(request, "AI "):
		var round string
		var seq, gun, kind int
		if n, e := fmt.Sscan(request[3:], &round, &seq, &gun, &kind); e != nil || n != 4 || seq <= 0 || len(round) > 32 {
			return "ERROR"
		}
		c, err = s.reward(id, fmt.Sprintf("ai/%s/%d", round, seq), gun, kind, round, now)
		if errors.Is(err, sql.ErrNoRows) {
			return "EXPIRED"
		}
	default:
		return "ERROR"
	}
	if err != nil {
		return "ERROR"
	}
	var out strings.Builder
	fmt.Fprint(&out, "STATE ", id, " ", name, " ", c.XP/4, " ", c.Used/4)
	for _, xp := range c.Guns {
		fmt.Fprintf(&out, " %d", xp/4)
	}
	for _, slot := range c.Slots {
		fmt.Fprintf(&out, " %d %d %s|", slot.Revision, slot.Kit, slot.Name)
	}
	return out.String()
}
