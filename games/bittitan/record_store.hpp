#pragma once
#include "birch/path.hpp"
#include <filesystem>
#include <iostream>
#include <sqlite3.h>
namespace bittitan {
// Keep only the quickest adjusted finish, including concurrent game sessions.
class CourseRecord {
    sqlite3 *db_{};

    struct Stmt {
        sqlite3_stmt *ptr{};
        ~Stmt() {
            sqlite3_finalize(ptr);
        }
        Stmt() = default;
        Stmt(const Stmt &) = delete;
        Stmt &operator=(const Stmt &) = delete;
    };

    static constexpr int kSchemaVersion = 1;

    bool check_version() {
        Stmt stmt;
        if (sqlite3_prepare_v2(db_, "PRAGMA user_version", -1, &stmt.ptr, nullptr) != SQLITE_OK ||
            sqlite3_step(stmt.ptr) != SQLITE_ROW)
            return false;
        const int version = sqlite3_column_int(stmt.ptr, 0);
        if (version == 0)
            return sqlite3_exec(db_, "PRAGMA user_version=1", nullptr, nullptr, nullptr) ==
                   SQLITE_OK;
        return version == kSchemaVersion;
    }

  public:
    explicit CourseRecord(const std::filesystem::path &file) {
        std::string path = ":memory:";
        if (!file.empty()) {
            std::error_code ec;
            if (file.has_parent_path())
                std::filesystem::create_directories(file.parent_path(), ec);
            path = birch::path_to_utf8(file);
        }
        if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK ||
            sqlite3_busy_timeout(db_, 2000) != SQLITE_OK ||
            sqlite3_exec(db_, "PRAGMA trusted_schema=OFF", nullptr, nullptr, nullptr) !=
                SQLITE_OK ||
            sqlite3_exec(db_,
                         "CREATE TABLE IF NOT EXISTS course_best(id INTEGER PRIMARY KEY,ticks "
                         "INTEGER NOT NULL CHECK(ticks > 0))",
                         nullptr, nullptr, nullptr) != SQLITE_OK ||
            !check_version()) {
            std::cerr << "Gauntlet record unavailable\n";
            sqlite3_close(db_);
            db_ = nullptr;
        }
    }
    CourseRecord(const CourseRecord &) = delete;
    CourseRecord &operator=(const CourseRecord &) = delete;
    ~CourseRecord() {
        sqlite3_close(db_);
    }
    int best() const {
        Stmt stmt;
        int ticks = 0;
        if (db_ &&
            sqlite3_prepare_v2(db_, "SELECT ticks FROM course_best WHERE id=1", -1, &stmt.ptr,
                               nullptr) == SQLITE_OK &&
            sqlite3_step(stmt.ptr) == SQLITE_ROW) {
            const int value = sqlite3_column_int(stmt.ptr, 0);
            if (value > 0)
                ticks = value;
        }
        return ticks;
    }
    bool submit(int ticks) {
        Stmt stmt;
        return db_ && ticks > 0 &&
               sqlite3_prepare_v2(db_,
                                  "INSERT INTO course_best VALUES(1,?) ON CONFLICT(id) DO "
                                  "UPDATE SET ticks=min(ticks,excluded.ticks)",
                                  -1, &stmt.ptr, nullptr) == SQLITE_OK &&
               sqlite3_bind_int(stmt.ptr, 1, ticks) == SQLITE_OK &&
               sqlite3_step(stmt.ptr) == SQLITE_DONE;
    }
};
} // namespace bittitan
