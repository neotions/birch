//go:build bittitan

package main

import (
	"birch.local/dcaccounts/internal/accounts"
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

func openIdentities(dir string) (accounts.Store, error) {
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
	if _, err := tx.Exec(`CREATE TABLE IF NOT EXISTS former_names(
        version INTEGER PRIMARY KEY AUTOINCREMENT,
        name_key TEXT NOT NULL UNIQUE,
        owner INTEGER NOT NULL REFERENCES accounts(id)
    ) STRICT`); err != nil {
		return err
	}
	if err := initCareer(tx); err != nil {
		return err
	}
	return tx.Commit()
}

func (s *identityStore) Lookup(ctx context.Context, subject string) (id, name string, err error) {
	if !validDiscordID(subject) {
		return "", "", errProtocol
	}
	err = s.db.QueryRowContext(ctx, "SELECT id,username FROM accounts WHERE discord_id=?", subject).Scan(&id, &name)
	if errors.Is(err, sql.ErrNoRows) {
		return "", "", nil
	}
	return
}

func (s *identityStore) Reservation(ctx context.Context, key string) (r accounts.Reservation, err error) {
	err = s.db.QueryRowContext(ctx, "SELECT version,owner FROM former_names WHERE name_key=?", key).Scan(&r.Version, &r.Owner)
	if errors.Is(err, sql.ErrNoRows) {
		return accounts.Reservation{}, nil
	}
	return
}

// A rename or a competing claim may have taken place during the room probes.
// The generation is never reused, even for two changes by the same owner.
func consumeReservation(ctx context.Context, tx *sql.Tx, name string, r accounts.Reservation) error {
	if !accounts.ValidName(name) {
		return accounts.ErrInvalidName
	}
	key := strings.ToLower(name)
	if r.Version == 0 {
		var held bool
		if err := tx.QueryRowContext(ctx, "SELECT EXISTS(SELECT 1 FROM former_names WHERE name_key=?)", key).Scan(&held); err != nil {
			return err
		}
		if held {
			return accounts.ErrNameTaken
		}
		return nil
	}
	result, err := tx.ExecContext(ctx, "DELETE FROM former_names WHERE name_key=? AND version=? AND owner=?", key, r.Version, r.Owner)
	if err != nil {
		return err
	}
	count, err := result.RowsAffected()
	if err != nil {
		return err
	}
	if count != 1 {
		return accounts.ErrNameTaken
	}
	return nil
}

func (s *identityStore) Claim(ctx context.Context, subject, requested string, checked accounts.Reservation) (string, string, error) {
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
	err = tx.QueryRowContext(ctx, "SELECT id, username FROM accounts WHERE discord_id=?", subject).Scan(&id, &name)
	if errors.Is(err, sql.ErrNoRows) {
		if err = consumeReservation(ctx, tx, requested, checked); err != nil {
			return "", "", err
		}
		err = tx.QueryRowContext(ctx, `INSERT INTO accounts(discord_id,username)
            VALUES (?,?) ON CONFLICT(name_key) DO NOTHING RETURNING id, username`,
			subject, requested).Scan(&id, &name)
		if errors.Is(err, sql.ErrNoRows) {
			return "", "", accounts.ErrNameTaken
		}
	}
	if err != nil {
		return "", "", err
	}
	if err = tx.Commit(); err != nil {
		return "", "", err
	}
	return strconv.FormatInt(id, 10), name, nil
}

func (s *identityStore) Rename(ctx context.Context, id, requested string, checked accounts.Reservation) error {
	tx, err := s.db.BeginTx(ctx, &sql.TxOptions{Isolation: sql.LevelSerializable})
	if err != nil {
		return err
	}
	defer tx.Rollback()
	var previous string
	if err = tx.QueryRowContext(ctx, "SELECT name_key FROM accounts WHERE id=?", id).Scan(&previous); err != nil {
		return err
	}
	if err = consumeReservation(ctx, tx, requested, checked); err != nil {
		return err
	}
	if previous != strings.ToLower(requested) {
		if _, err = tx.ExecContext(ctx, "INSERT INTO former_names(name_key,owner) VALUES(?,?)", previous, id); err != nil {
			return err
		}
	}
	result, err := tx.ExecContext(ctx, "UPDATE OR IGNORE accounts SET username=? WHERE id=?", requested, id)
	if err != nil {
		return err
	}
	count, err := result.RowsAffected()
	if err != nil {
		return err
	}
	if count != 1 {
		return accounts.ErrNameTaken
	}
	return tx.Commit()
}
