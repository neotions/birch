//go:build bittitan

package main

import (
	"context"
	"database/sql"
	"errors"
	"fmt"
	"path/filepath"
	"strconv"
	"strings"

	_ "github.com/ncruces/go-sqlite3/driver"
	_ "github.com/ncruces/go-sqlite3/embed"
)

// The account service owns this file under the existing server directory lock.
// Character saves and Bit Titan gameplay data do not own username reservations.
type identityStore struct{ db *sql.DB }

func openIdentities(dir string) (identityRegistry, error) {
	db, err := sql.Open("sqlite3", filepath.Join(dir, "bittitan-accounts.sqlite"))
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(1)
	store := &identityStore{db}
	if err := store.migrate(); err != nil {
		db.Close()
		return nil, fmt.Errorf("open Bit Titan accounts: %w", err)
	}
	if err := store.recoverAwards(); err != nil {
		db.Close()
		return nil, fmt.Errorf("recover pending awards: %w", err)
	}
	return store, nil
}

func (s *identityStore) Close() error { return s.db.Close() }

func (s *identityStore) migrate() error {
	tx, err := s.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	var version int
	if err := tx.QueryRow("PRAGMA user_version").Scan(&version); err != nil {
		return err
	}
	switch version {
	case 0:
		if _, err := tx.Exec(`CREATE TABLE accounts (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            discord_id TEXT NOT NULL UNIQUE,
            username TEXT NOT NULL CHECK (
                length(username) BETWEEN 3 AND 16 AND
                username NOT GLOB '*[^a-zA-Z0-9_-]*' AND username GLOB '*[a-zA-Z0-9]*'
            ),
            name_key TEXT GENERATED ALWAYS AS (lower(username)) STORED UNIQUE
        ) STRICT`); err != nil {
			return err
		}
		if _, err := tx.Exec("PRAGMA user_version = 1"); err != nil {
			return err
		}
	case 1:
		if _, err := tx.Exec("SELECT id, discord_id, username, name_key FROM accounts LIMIT 0"); err != nil {
			return err
		}
	default:
		return fmt.Errorf("unsupported account schema %d", version)
	}
	if err := initCareer(tx); err != nil {
		return err
	}
	return tx.Commit()
}

// Resolve a verified subject first. On subsequent joins the client cannot rename
// the account or take another player's name by changing its local pilot field.
func (s *identityStore) resolve(ctx context.Context, subject, requested string) (string, string, error) {
	if !validDiscordID(subject) {
		return "", "", errProtocol
	}
	tx, err := s.db.BeginTx(ctx, &sql.TxOptions{Isolation: sql.LevelSerializable})
	if err != nil {
		return "", "", err
	}
	defer tx.Rollback()
	var id int64
	var name string
	err = tx.QueryRowContext(ctx, "SELECT id, username FROM accounts WHERE discord_id = ?", subject).Scan(&id, &name)
	if errors.Is(err, sql.ErrNoRows) {
		if len(requested) < 3 || !validName(requested) || strings.Contains(requested, " ") {
			return "", "", errInvalidUsername
		}
		err = tx.QueryRowContext(ctx, `INSERT INTO accounts(discord_id, username)
            VALUES (?, ?) ON CONFLICT(name_key) DO NOTHING RETURNING id, username`,
			subject, requested).Scan(&id, &name)
		if errors.Is(err, sql.ErrNoRows) {
			return "", "", errTakenUsername
		}
	}
	if err != nil {
		return "", "", err
	}
	if err := tx.Commit(); err != nil {
		return "", "", err
	}
	return strconv.FormatInt(id, 10), name, nil
}
