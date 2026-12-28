#pragma once
#include "../shared/identity/player_name.hpp"
#include "birch/path.hpp"
#include "game.hpp"
#include <sqlite3.h>
namespace bittitan {
inline constexpr int threshold(int level, bool gun = false) {
    const int n = level - 1;
    // Initial pacing targets, in cumulative XP. Level 55 is exactly 675,000.
    return gun ? 360 * n + 25 * n * (n - 1) : 1400 * n + int((599400LL * n * (n - 1)) / (54 * 53));
}
inline int career_level(std::int64_t xp, bool gun = false) {
    int level = 1;
    while (level < (gun ? 30 : 55) && xp >= threshold(level + 1, gun))
        ++level;
    return level;
}
struct Preset {
    std::string name;
    Loadout kit{};
    int revision{};
    bool dirty{};
};
struct Presets {
    std::array<Preset, 5> slots{};
    int selected{};
    Presets() {
        for (int i = 0; i < 5; ++i)
            slots[i].name = "Custom Class " + std::to_string(i + 1);
    }
    std::string owner{"guest"};
    sqlite3 *db{}; // Borrowed from the client for the play loop only.
    std::array<std::optional<Preset>, 5> conflicts{};
    void remember(const std::string &account) const {
        sqlite3_stmt *q{};
        if (db && sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO active_profile VALUES(1,?)", -1,
                                     &q, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(q, 1, account.c_str(), -1, SQLITE_STATIC);
            sqlite3_step(q);
        }
        sqlite3_finalize(q);
    }
    bool restore(std::string_view confirmedOwner = {}) {
        std::string account = "guest";
        sqlite3_stmt *q{};
        if (db &&
            sqlite3_prepare_v2(db, "SELECT owner FROM active_profile WHERE id=1", -1, &q,
                               nullptr) == SQLITE_OK &&
            sqlite3_step(q) == SQLITE_ROW && sqlite3_column_bytes(q, 0) > 0 &&
            sqlite3_column_bytes(q, 0) <= 64)
            account = reinterpret_cast<const char *>(sqlite3_column_text(q, 0));
        sqlite3_finalize(q);
        // An older unscoped owner is retained in storage but never assumed to be
        // the same account after a server reset.
        if (account != confirmedOwner)
            account = "guest";
        return select_owner(account);
    }
    void merge(int i, const Preset &remote) {
        auto &local = slots[i];
        if (!local.dirty ||
            (local.name == remote.name && local.kit.packed() == remote.kit.packed())) {
            local = remote;
            conflicts[i].reset();
        } else if (local.revision != remote.revision)
            conflicts[i] = remote;
    }
    bool select_owner(std::string account) {
        Presets next;
        next.db = db;
        next.owner = std::move(account);
        sqlite3_stmt *q{};
        if (!db ||
            sqlite3_prepare_v2(
                db, "SELECT slot,name,kit,revision,dirty,active FROM pilot_classes WHERE owner=?",
                -1, &q, nullptr) != SQLITE_OK)
            return false;
        sqlite3_bind_text(q, 1, next.owner.c_str(), -1, SQLITE_TRANSIENT);
        int rc;
        while ((rc = sqlite3_step(q)) == SQLITE_ROW) {
            int i = sqlite3_column_int(q, 0);
            const auto code = sqlite3_column_int64(q, 2);
            if (sqlite3_column_type(q, 2) != SQLITE_INTEGER || code < 0 || code >= Loadout::limit)
                continue;
            auto kit = Loadout::unpack(int(code));
            auto name = reinterpret_cast<const char *>(sqlite3_column_text(q, 1));
            if (i < 0 || i >= 5 || !kit.valid() || !name || sqlite3_column_bytes(q, 1) > 16 ||
                !birch::identity::valid_player_name(name))
                continue;
            next.slots[i] = {name, kit, sqlite3_column_int(q, 3), sqlite3_column_int(q, 4) != 0};
            if (sqlite3_column_int(q, 5))
                next.selected = i;
        }
        sqlite3_finalize(q);
        if (rc != SQLITE_DONE)
            return false;
        *this = std::move(next);
        return true;
    }
    bool persist() const {
        if (!db)
            return false;
        if (sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK)
            return false;
        sqlite3_stmt *q{};
        bool ok =
            sqlite3_prepare_v2(
                db,
                "INSERT OR REPLACE INTO pilot_classes(owner,slot,name,kit,revision,dirty,active) "
                "VALUES(?,?,?,?,?,?,?)",
                -1, &q, nullptr) == SQLITE_OK;
        for (int i = 0; ok && i < 5; ++i) {
            auto &a = slots[i];
            sqlite3_reset(q);
            ok = sqlite3_bind_text(q, 1, owner.c_str(), -1, SQLITE_STATIC) == SQLITE_OK &&
                 sqlite3_bind_int(q, 2, i) == SQLITE_OK &&
                 sqlite3_bind_text(q, 3, a.name.c_str(), -1, SQLITE_STATIC) == SQLITE_OK &&
                 sqlite3_bind_int(q, 4, a.kit.packed()) == SQLITE_OK &&
                 sqlite3_bind_int(q, 5, a.revision) == SQLITE_OK &&
                 sqlite3_bind_int(q, 6, a.dirty) == SQLITE_OK &&
                 sqlite3_bind_int(q, 7, selected == i) == SQLITE_OK &&
                 sqlite3_step(q) == SQLITE_DONE;
        }
        sqlite3_finalize(q);
        if (ok && sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK)
            return true;
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        return false;
    }
};
struct ClassDatabase {
    sqlite3 *db{};
    explicit ClassDatabase(const std::filesystem::path &path) {
        if (sqlite3_open(path.empty() ? ":memory:" : birch::path_to_utf8(path).c_str(), &db) !=
                SQLITE_OK ||
            sqlite3_exec(db,
                         "CREATE TABLE IF NOT EXISTS active_profile(id INTEGER PRIMARY KEY,owner "
                         "TEXT NOT NULL);"
                         "CREATE TABLE IF NOT EXISTS pilot_classes(owner TEXT,slot INTEGER,name "
                         "TEXT NOT NULL,kit INTEGER,revision INTEGER,dirty INTEGER,active "
                         "INTEGER,PRIMARY KEY(owner,slot))",
                         nullptr, nullptr, nullptr) != SQLITE_OK) {
            sqlite3_close(db);
            db = nullptr;
        }
    }
    ClassDatabase(const ClassDatabase &) = delete;
    ~ClassDatabase() {
        sqlite3_close(db);
    }
};
} // namespace bittitan
