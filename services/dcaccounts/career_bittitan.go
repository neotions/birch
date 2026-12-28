//go:build bittitan

package main

import (
	"birch.local/dcaccounts/internal/accounts"
	"crypto/sha256"
	"database/sql"
	"encoding/json"
	"errors"
	"fmt"
	"time"
)

func initCareer(tx *sql.Tx) error {
	_, err := tx.Exec(`CREATE TABLE IF NOT EXISTS careers(account INTEGER PRIMARY KEY REFERENCES accounts(id),state TEXT NOT NULL);
 CREATE TABLE IF NOT EXISTS reward_receipts(account INTEGER, receipt TEXT, PRIMARY KEY(account,receipt));
 CREATE TABLE IF NOT EXISTS pending_official(account INTEGER,receipt TEXT,gun INTEGER,kind INTEGER,PRIMARY KEY(account,receipt));
 CREATE TABLE IF NOT EXISTS game_sessions(hash BLOB PRIMARY KEY, account INTEGER REFERENCES accounts(id),expires INTEGER);
 CREATE TABLE IF NOT EXISTS ai_rounds(id TEXT PRIMARY KEY,account INTEGER,expires INTEGER);`)
	return err
}
func (s *identityStore) change(account string, now time.Time, mutate func(*sql.Tx, *accounts.Career) error) (accounts.Career, error) {
	var c accounts.Career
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
			c.Slots[i] = accounts.Class{Name: fmt.Sprintf("Custom Class %d", i+1), Kit: 5}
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
func (s *identityStore) reward(account, receipt string, gun, kind int, aiRound string, now time.Time) (accounts.Career, error) {
	return s.change(account, now, func(tx *sql.Tx, c *accounts.Career) error {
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
		return c.Award(gun, kind, aiRound != "")
	})
}
func (s *identityStore) Record(reward accounts.Reward) error {
	_, err := s.db.Exec("INSERT OR IGNORE INTO pending_official VALUES(?,?,?,?)", reward.Account, reward.Receipt, reward.Gun, reward.Kind)
	if err != nil {
		return err
	}
	return s.settle(reward.Account, reward.Receipt, reward.Gun, reward.Kind)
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
func (s *identityStore) IssueSession(id string) (string, error) {
	token := randomString(32)
	hash := sha256.Sum256([]byte(token))
	_, err := s.db.Exec("INSERT INTO game_sessions VALUES(?,?,?)", hash[:], id, time.Now().Add(30*24*time.Hour).Unix())
	return token, err
}
func (s *identityStore) Session(token string) (id, name string, err error) {
	hash := sha256.Sum256([]byte(token))
	err = s.db.QueryRow("SELECT a.id,a.username FROM game_sessions g JOIN accounts a ON g.account=a.id WHERE hash=? AND expires>?", hash[:], time.Now().Unix()).Scan(&id, &name)
	if errors.Is(err, sql.ErrNoRows) {
		err = accounts.ErrSignedOut
	}
	return
}

func (s *identityStore) Logout(token string) error {
	hash := sha256.Sum256([]byte(token))
	_, err := s.db.Exec("DELETE FROM game_sessions WHERE hash=?", hash[:])
	return err
}

func (s *identityStore) ReadCareer(id string) (accounts.Career, error) {
	return s.change(id, time.Now(), nil)
}

func (s *identityStore) SaveClass(id string, index int, slot accounts.Class) (accounts.Career, error) {
	if index < 0 || index >= 5 || slot.Revision < 0 || !accounts.ValidKit(slot.Kit) || !validName(slot.Name) {
		return accounts.Career{}, errProtocol
	}
	return s.change(id, time.Now(), func(_ *sql.Tx, c *accounts.Career) error {
		if c.Slots[index].Revision == slot.Revision {
			slot.Revision++
			c.Slots[index] = slot
		}
		return nil
	})
}
