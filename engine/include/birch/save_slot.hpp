#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace birch {

enum class SaveSlotStatus { ok, missing, incompatible, corrupt, conflict, io_error };

struct SaveSnapshot {
    std::uint32_t version;
    std::string payload; // Opaque bytes. Only the game can decode their meaning.
    friend bool operator==(const SaveSnapshot &, const SaveSnapshot &) = default;
};

struct SaveSlotRead {
    SaveSlotStatus status;
    std::optional<SaveSnapshot> snapshot{};
};

// One local slot. A read does not create files. Replacement is transactional
// and succeeds only if the current record still matches what the caller read.
class SaveSlot {
  public:
    static constexpr std::size_t max_payload_bytes = 64 * 1024;
    explicit SaveSlot(std::filesystem::path path);
    [[nodiscard]] SaveSlotRead read(std::uint32_t expectedVersion) const;
    [[nodiscard]] SaveSlotStatus replace(const SaveSlotRead &previous, const SaveSnapshot &next) const;

  private:
    std::filesystem::path path_;
};

} // namespace birch
