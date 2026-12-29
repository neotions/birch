#include "birch/path.hpp"
#include "birch/save_slot.hpp"
#include "save_slot_fixture.hpp"

#include <gtest/gtest.h>
#include <sqlite3.h>

#include <chrono>
#include <fstream>
#include <memory>

namespace {
using namespace birch;

TEST_F(SaveSlotTest, MissingReadDoesNotCreateAFileAndPayloadSurvivesReopening) {
    const auto path = base / "profile" / "character.sqlite3";
    SaveSlot first{path};
    const auto empty = first.read(1);
    EXPECT_EQ(empty.status, SaveSlotStatus::missing);
    EXPECT_FALSE(std::filesystem::exists(path.parent_path()));
    const SaveSnapshot binary{1, std::string{"A\0B", 3}};
    ASSERT_EQ(first.replace(empty, binary), SaveSlotStatus::ok);
    EXPECT_EQ(SaveSlot{path}.read(1).snapshot, binary);
}

TEST_F(SaveSlotTest, StaleWriterAndUnsupportedVersionCannotReplaceTheSlot) {
    const auto path = base / "character.sqlite3";
    const SaveSlot slot{path};
    ASSERT_EQ(slot.replace(slot.read(1), {1, "10"}), SaveSlotStatus::ok);
    const auto stale = slot.read(1);
    ASSERT_EQ(slot.replace(stale, {1, "13"}), SaveSlotStatus::ok);
    EXPECT_EQ(slot.replace(stale, {1, "99"}), SaveSlotStatus::conflict);
    const auto unknown = slot.read(2);
    EXPECT_EQ(unknown.status, SaveSlotStatus::incompatible);
    EXPECT_EQ(slot.replace(unknown, {2, "99"}), SaveSlotStatus::incompatible);
    EXPECT_EQ(slot.read(1).snapshot, (SaveSnapshot{1, "13"}));
}

TEST_F(SaveSlotTest, FailedDatabaseWriteRetainsThePreviousRecord) {
    const auto path = base / "character.sqlite3";
    const SaveSlot slot{path};
    ASSERT_EQ(slot.replace(slot.read(1), {1, "13"}), SaveSlotStatus::ok);
    const auto before = slot.read(1);
    {
        sqlite3 *raw{};
        const auto result = sqlite3_open(path_to_utf8(path).c_str(), &raw);
        const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
        ASSERT_EQ(result, SQLITE_OK);
        ASSERT_EQ(sqlite3_exec(db.get(), "CREATE TRIGGER fail_update BEFORE UPDATE ON save_slot "
                                        "BEGIN SELECT RAISE(ABORT, 'injected failure'); END;",
                               nullptr, nullptr, nullptr), SQLITE_OK);
    }
    EXPECT_EQ(slot.replace(before, {1, "18"}), SaveSlotStatus::io_error);
    EXPECT_EQ(SaveSlot{path}.read(1).snapshot, before.snapshot);
}

TEST_F(SaveSlotTest, CorruptFileIsNotOverwritten) {
    const auto badFile = base / "broken.sqlite3";
    { std::ofstream raw{badFile}; raw << "non-database bytes\n"; }
    const SaveSlot broken{badFile};
    ASSERT_EQ(broken.read(1).status, SaveSlotStatus::corrupt);
    EXPECT_EQ(broken.replace(broken.read(1), {1, "15"}), SaveSlotStatus::corrupt);
}
} // namespace
