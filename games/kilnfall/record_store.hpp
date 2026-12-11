#pragma once
#include "birch/path.hpp"
#include <filesystem>
#include <iostream>
#include <sqlite3.h>
namespace kilnfall {
// Keep only the quickest adjusted finish, including concurrent game sessions.
class CourseRecord {
    sqlite3 *db_{};

  public:
    explicit CourseRecord(const std::filesystem::path &file) {
        auto path = file.empty() ? std::string(":memory:") : birch::path_to_utf8(file);
        if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK ||
            sqlite3_exec(db_,
                         "CREATE TABLE IF NOT EXISTS course_best(id INTEGER PRIMARY KEY,ticks "
                         "INTEGER NOT NULL)",
                         nullptr, nullptr, nullptr) != SQLITE_OK) {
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
        sqlite3_stmt *stmt{};
        int ticks = 0;
        if (db_ &&
            sqlite3_prepare_v2(db_, "SELECT ticks FROM course_best WHERE id=1", -1, &stmt,
                               nullptr) == SQLITE_OK &&
            sqlite3_step(stmt) == SQLITE_ROW)
            ticks = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
        return ticks;
    }
    bool submit(int ticks) {
        sqlite3_stmt *stmt{};
        bool ok = db_ && ticks > 0 &&
                  sqlite3_prepare_v2(db_,
                                     "INSERT INTO course_best VALUES(1,?) ON CONFLICT(id) DO "
                                     "UPDATE SET ticks=min(ticks,excluded.ticks)",
                                     -1, &stmt, nullptr) == SQLITE_OK &&
                  sqlite3_bind_int(stmt, 1, ticks) == SQLITE_OK &&
                  sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        return ok;
    }
};
} // namespace kilnfall
