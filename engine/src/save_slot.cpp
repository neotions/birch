#include "birch/save_slot.hpp"
#include "birch/path.hpp"

#include <sqlite3.h>

#include <memory>
#include <utility>

namespace birch {
namespace {
constexpr int applicationId = 0x42524348; // BRCH
using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
struct SqlError { int code; };

void require(int actual, int expected = SQLITE_OK) {
    if (actual != expected)
        throw SqlError{actual};
}

Database open(const std::filesystem::path &file, int flags) {
    sqlite3 *raw{};
    const int result = sqlite3_open_v2(path_to_utf8(file).c_str(), &raw, flags, nullptr);
    Database db(raw, sqlite3_close);
    require(result);
    require(sqlite3_busy_timeout(db.get(), 350));
    sqlite3_limit(db.get(), SQLITE_LIMIT_LENGTH, static_cast<int>(SaveSlot::max_payload_bytes) + 1024);
    return db;
}

void exec(sqlite3 *db, const char *sql) {
    require(sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}

Statement prepare(sqlite3 *db, const char *sql) {
    sqlite3_stmt *raw{};
    const auto result = sqlite3_prepare_v2(db, sql, -1, &raw, nullptr);
    Statement statement(raw, sqlite3_finalize);
    require(result);
    return statement;
}

int scalar(sqlite3 *db, const char *sql) {
    const auto query = prepare(db, sql);
    require(sqlite3_step(query.get()), SQLITE_ROW);
    return sqlite3_column_int(query.get(), 0);
}

SaveSlotStatus failure(int code) {
    switch (code & 255) {
    case SQLITE_CORRUPT: case SQLITE_NOTADB: case SQLITE_SCHEMA: case SQLITE_TOOBIG: return SaveSlotStatus::corrupt;
    default: return SaveSlotStatus::io_error;
    }
}

SaveSlotRead read_row(sqlite3 *db, std::uint32_t version) {
    if (scalar(db, "PRAGMA application_id") != applicationId)
        return {SaveSlotStatus::corrupt};
    // Never read an unexpectedly large record into the application.
    const auto query = prepare(db, "SELECT version, length(payload), payload FROM save_slot WHERE id=1");
    const auto row = sqlite3_step(query.get());
    if (row == SQLITE_DONE)
        return {SaveSlotStatus::missing};
    require(row, SQLITE_ROW);
    const auto storedVersion = sqlite3_column_int64(query.get(), 0);
    const auto bytes = sqlite3_column_int64(query.get(), 1);
    if (sqlite3_column_type(query.get(), 0) != SQLITE_INTEGER || storedVersion <= 0 ||
        sqlite3_column_type(query.get(), 2) != SQLITE_BLOB || bytes < 0 ||
        bytes > static_cast<sqlite3_int64>(SaveSlot::max_payload_bytes))
        return {SaveSlotStatus::corrupt};
    if (storedVersion != version)
        return {SaveSlotStatus::incompatible};
    const auto *blob = static_cast<const char *>(sqlite3_column_blob(query.get(), 2));
    if (!blob && bytes != 0)
        return {SaveSlotStatus::io_error};
    return {SaveSlotStatus::ok, SaveSnapshot{version, {blob ? blob : "", static_cast<std::size_t>(bytes)}}};
}
} // namespace

SaveSlot::SaveSlot(std::filesystem::path path) : path_(std::move(path)) {}

SaveSlotRead SaveSlot::read(std::uint32_t expectedVersion) const {
    std::error_code ec;
    const auto exists = std::filesystem::exists(path_, ec);
    if (ec || path_.empty() || expectedVersion == 0)
        return {SaveSlotStatus::io_error};
    if (!exists)
        return {SaveSlotStatus::missing};
    try {
        const auto db = open(path_, SQLITE_OPEN_READONLY);
        return read_row(db.get(), expectedVersion);
    } catch (const SqlError &error) {
        return {failure(error.code)};
    }
}

SaveSlotStatus SaveSlot::replace(const SaveSlotRead &previous, const SaveSnapshot &next) const {
    if (previous.status != SaveSlotStatus::ok && previous.status != SaveSlotStatus::missing)
        return previous.status;
    if (path_.empty() || next.version == 0 || next.payload.size() > max_payload_bytes ||
        (previous.status == SaveSlotStatus::ok &&
         (!previous.snapshot || previous.snapshot->version != next.version)))
        return SaveSlotStatus::incompatible;
    std::error_code ec;
    const auto existed = std::filesystem::exists(path_, ec);
    if (ec)
        return SaveSlotStatus::io_error;
    if (!existed && previous.status != SaveSlotStatus::missing)
        return SaveSlotStatus::conflict;
    if (!path_.parent_path().empty()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
        if (ec)
            return SaveSlotStatus::io_error;
    }
    try {
        const auto db = open(path_, SQLITE_OPEN_READWRITE | (existed ? 0 : SQLITE_OPEN_CREATE));
        exec(db.get(), "PRAGMA synchronous=FULL");
        exec(db.get(), "BEGIN IMMEDIATE");
        // A newly created empty database has no application id. Do not adopt
        // unrelated databases or replace another writer's first record.
        if (!existed && scalar(db.get(), "PRAGMA application_id") == 0 &&
            scalar(db.get(), "SELECT count(*) FROM sqlite_schema") == 0) {
            exec(db.get(), "PRAGMA application_id=0x42524348");
            exec(db.get(), "CREATE TABLE save_slot(id INTEGER PRIMARY KEY CHECK(id=1),"
                           "version INTEGER NOT NULL, payload BLOB NOT NULL) STRICT");
        }
        const auto live = read_row(db.get(), next.version);
        if (live.status != SaveSlotStatus::ok && live.status != SaveSlotStatus::missing)
            return live.status;
        if (live.status != previous.status || live.snapshot != previous.snapshot)
            return SaveSlotStatus::conflict;
        const auto write = prepare(db.get(), "INSERT INTO save_slot VALUES(1,?,?) "
                                             "ON CONFLICT(id) DO UPDATE SET version=excluded.version,payload=excluded.payload");
        require(sqlite3_bind_int64(write.get(), 1, next.version));
        require(sqlite3_bind_blob64(write.get(), 2, next.payload.data(), next.payload.size(), SQLITE_TRANSIENT));
        require(sqlite3_step(write.get()), SQLITE_DONE);
        exec(db.get(), "COMMIT");
        return SaveSlotStatus::ok;
    } catch (const SqlError &error) {
        // Closing the connection rolls back anything that didn't commit.
        return failure(error.code);
    }
}

} // namespace birch
