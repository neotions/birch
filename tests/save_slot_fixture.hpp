#pragma once

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>

namespace {
class SaveSlotTest : public testing::Test {
  protected:
    void SetUp() override {
        const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        base =
            std::filesystem::temp_directory_path() / ("birch-save-tests-" + std::to_string(ticks));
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

} // namespace
