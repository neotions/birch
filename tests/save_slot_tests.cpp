#include "birch/path.hpp"
#include "birch/save_slot.hpp"
#include "../games/dangerous_cavern/character_save.hpp"

#include <gtest/gtest.h>
#include <sqlite3.h>

#include <chrono>
#include <fstream>
#include <memory>

namespace {
using namespace birch;

class SaveSlotTest : public testing::Test {
  protected:
    void SetUp() override {
        const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        base = std::filesystem::temp_directory_path() / ("birch-save-tests-" + std::to_string(ticks));
        ASSERT_TRUE(std::filesystem::create_directory(base));
    }
    void TearDown() override {
        if (!base.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(base, ec);
        }
    }
    std::filesystem::path base;
};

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

TEST_F(SaveSlotTest, CorruptFileAndInvalidCharacterPayloadAreNotOverwritten) {
    const auto badFile = base / "broken.sqlite3";
    { std::ofstream raw{badFile}; raw << "non-database bytes\n"; }
    const SaveSlot broken{badFile};
    ASSERT_EQ(broken.read(1).status, SaveSlotStatus::corrupt);
    EXPECT_EQ(broken.replace(broken.read(1), {1, "15"}), SaveSlotStatus::corrupt);
    const auto validFile = base / "invalid_character.sqlite3";
    const SaveSlot slot{validFile};
    ASSERT_EQ(slot.replace(slot.read(1), {1, "nan"}), SaveSlotStatus::ok);
    dangerous_cavern::CharacterSave invalid{validFile};
    EXPECT_EQ(invalid.status(), SaveSlotStatus::corrupt);
    EXPECT_EQ(invalid.save(83.F), SaveSlotStatus::corrupt);
    EXPECT_EQ(slot.read(1).snapshot, (SaveSnapshot{1, "nan"}));
}

TEST_F(SaveSlotTest, NewAndReopenedCharacterProvideTheCorrectAttributeRange) {
    const auto path = base / "character.sqlite3";
    {
        dangerous_cavern::CharacterSave fresh{path};
        EXPECT_EQ(fresh.status(), SaveSlotStatus::missing);
        EXPECT_EQ(fresh.experience().initial, 0.F);
        ASSERT_EQ(fresh.save(83.125F), SaveSlotStatus::ok);
    }
    dangerous_cavern::CharacterSave reopened{path};
    EXPECT_EQ(reopened.status(), SaveSlotStatus::ok);
    EXPECT_EQ(reopened.experience().initial, 83.125F);
    EXPECT_EQ(reopened.save(-10.F), SaveSlotStatus::corrupt);
}
} // namespace
