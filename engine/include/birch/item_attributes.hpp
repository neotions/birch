#pragma once

#include "birch/math.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace birch {

// IDs are assigned by game content. The engine gives no special meaning to any value.
struct ItemAttributeId {
    std::uint16_t value{};
    constexpr bool operator==(const ItemAttributeId &) const noexcept = default;
};

struct ItemAttributeRange {
    std::int32_t minimum{}, maximum{}, current{};
};

struct ItemAttributeEntry {
    ItemAttributeId id;
    ItemAttributeRange range;
};

// Optional per-item-instance state. Copying an item component copies its values;
// game systems can also prepare a copy and publish it only once a world edit commits.
class ItemAttributes {
  public:
    static constexpr std::size_t capacity = 8;

    [[nodiscard]] constexpr std::size_t size() const noexcept {
        return size_;
    }
    [[nodiscard]] constexpr std::span<const ItemAttributeEntry> entries() const noexcept {
        return {entries_.data(), size()};
    }
    [[nodiscard]] constexpr const ItemAttributeRange *get(ItemAttributeId id) const noexcept {
        const auto i = index_of(id);
        return i != capacity ? &entries_[i].range : nullptr;
    }

    // Invalid/duplicate definitions fail without replacing any existing state.
    [[nodiscard]] constexpr bool define(ItemAttributeId id, ItemAttributeRange value) noexcept {
        if (size() == capacity || value.current < value.minimum || value.current > value.maximum ||
            index_of(id) != capacity)
            return false;
        entries_[size_++] = {id, value};
        return true;
    }

    [[nodiscard]] constexpr bool set(ItemAttributeId id, std::int64_t value) noexcept {
        const auto i = index_of(id);
        if (i == capacity || value < entries_[i].range.minimum || value > entries_[i].range.maximum)
            return false;
        entries_[i].range.current = static_cast<std::int32_t>(value);
        return true;
    }
    template <std::unsigned_integral UInt>
    [[nodiscard]] constexpr bool set(ItemAttributeId id, UInt value) noexcept {
        // Reject oversized unsigned input before any conversion to a signed type.
        if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
            return false;
        return set(id, static_cast<std::int64_t>(value));
    }

    [[nodiscard]] constexpr bool can_spend(ItemAttributeId id,
                                           std::uint64_t amount) const noexcept {
        const auto *range = get(id);
        return range && amount <= remaining(*range);
    }
    [[nodiscard]] constexpr bool spend(ItemAttributeId id, std::uint64_t amount) noexcept {
        const auto i = index_of(id);
        if (i == capacity)
            return false;
        auto &range = entries_[i].range;
        if (amount > remaining(range))
            return false;
        // Accepted amounts are at most UINT32_MAX; subtract wide before narrowing.
        range.current = static_cast<std::int32_t>(static_cast<std::int64_t>(range.current) -
                                                  static_cast<std::int64_t>(amount));
        return true;
    }

  private:
    [[nodiscard]] static constexpr std::uint64_t
    remaining(const ItemAttributeRange &range) noexcept {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(range.current) - range.minimum);
    }
    [[nodiscard]] constexpr std::size_t index_of(ItemAttributeId id) const noexcept {
        for (std::size_t i = 0; i < size(); ++i)
            if (entries_[i].id == id)
                return i;
        return capacity;
    }

    std::array<ItemAttributeEntry, capacity> entries_{};
    std::uint8_t size_{};
};

// Typed, fixed-point gameplay scalar. The schema owns its decimal precision;
// no implicit conversion from a floating-point value or bool is provided.
struct ItemScalar {
    std::int32_t raw{};
    constexpr bool operator==(const ItemScalar &) const noexcept = default;
};

using ItemAttributeValue = std::variant<ItemScalar, Vec3, bool>;

struct ItemAttributeSpec {
    ItemAttributeId id;
    std::string key;
    ItemAttributeValue defaultValue;
    ItemAttributeRange scalarRange{};
    std::uint8_t decimalPlaces{};
    bool spendable{};
    std::optional<Aabb> vectorBounds{};
    std::string unit{};

    [[nodiscard]] static ItemAttributeSpec scalar(ItemAttributeId id, std::string key,
                                                  ItemAttributeRange range, std::uint8_t places = 0,
                                                  bool spendable = false, std::string unit = {}) {
        return {id, std::move(key), ItemScalar{range.current}, range, places, spendable,
                {}, std::move(unit)};
    }
    [[nodiscard]] static ItemAttributeSpec vector(ItemAttributeId id, std::string key, Vec3 value,
                                                  std::optional<Aabb> bounds = {}) {
        return {id, std::move(key), value, {}, 0, false, bounds, {}};
    }
    [[nodiscard]] static ItemAttributeSpec boolean(ItemAttributeId id, std::string key,
                                                   bool value) {
        return {id, std::move(key), value};
    }

    [[nodiscard]] bool accepts(const ItemAttributeValue &candidate) const noexcept {
        if (candidate.index() != defaultValue.index())
            return false;
        if (const auto *value = std::get_if<ItemScalar>(&candidate))
            return value->raw >= scalarRange.minimum && value->raw <= scalarRange.maximum;
        if (const auto *value = std::get_if<Vec3>(&candidate))
            return finite(*value) && (!vectorBounds || vectorBounds->contains(*value));
        return std::holds_alternative<bool>(candidate);
    }
};

// An item definition owns this immutable, validated schema. Live instances keep
// it alive, share its metadata, and store only their own values and overrides.
class ItemAttributeSchema {
  public:
    static constexpr std::size_t capacity = ItemAttributes::capacity;
    static constexpr std::uint8_t maxDecimalPlaces = 6;

    [[nodiscard]] static std::shared_ptr<const ItemAttributeSchema>
    create(std::span<const ItemAttributeSpec> specs) {
        return std::shared_ptr<const ItemAttributeSchema>(new ItemAttributeSchema(specs));
    }

    [[nodiscard]] static std::shared_ptr<const ItemAttributeSchema>
    create(std::initializer_list<ItemAttributeSpec> specs) {
        return create(std::span{specs.begin(), specs.size()});
    }

    [[nodiscard]] std::span<const ItemAttributeSpec> entries() const noexcept {
        return {entries_.data(), size_};
    }

    [[nodiscard]] const ItemAttributeSpec *find(ItemAttributeId id) const noexcept {
        const auto index = index_of(id);
        return index == size_ ? nullptr : &entries_[index];
    }

    [[nodiscard]] const ItemAttributeSpec *find(std::string_view key) const noexcept {
        for (const auto &entry : entries())
            if (entry.key == key)
                return &entry;
        return nullptr;
    }

    ItemAttributeSchema(const ItemAttributeSchema &) = delete;
    ItemAttributeSchema &operator=(const ItemAttributeSchema &) = delete;

  private:
    friend class ItemInstanceAttributes;

    [[nodiscard]] static constexpr bool valid_key(std::string_view key) noexcept {
        if (key.size() > 96)
            return false;
        const auto separator = key.find(':');
        if (separator == std::string_view::npos || separator == 0 || separator + 1 == key.size())
            return false;
        for (std::size_t i = 0; i < key.size(); ++i) {
            if (i == separator)
                continue;
            const char c = key[i];
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                c == '.' || (i > separator && c == '/'))
                continue;
            return false;
        }
        return true;
    }

    [[nodiscard]] static bool valid_spec(const ItemAttributeSpec &entry) noexcept {
        if (!valid_key(entry.key) || entry.unit.size() > 32 || !entry.accepts(entry.defaultValue))
            return false;
        if (const auto *value = std::get_if<ItemScalar>(&entry.defaultValue))
            return !entry.vectorBounds && entry.decimalPlaces <= maxDecimalPlaces &&
                   value->raw == entry.scalarRange.current;
        return entry.decimalPlaces == 0 && !entry.spendable && entry.unit.empty() &&
               (!entry.vectorBounds ||
                (std::holds_alternative<Vec3>(entry.defaultValue) && entry.vectorBounds->valid()));
    }

    explicit ItemAttributeSchema(std::span<const ItemAttributeSpec> specs) {
        if (specs.size() > capacity)
            throw std::invalid_argument("too many item attributes");
        for (const auto &entry : specs) {
            if (!valid_spec(entry))
                throw std::invalid_argument("invalid item attribute definition: " + entry.key);
            if (find(entry.id) || find(entry.key))
                throw std::invalid_argument("duplicate item attribute ID or key: " + entry.key);
            entries_[size_] = entry;
            ++size_;
        }
    }

    [[nodiscard]] std::size_t index_of(ItemAttributeId id) const noexcept {
        for (std::size_t i = 0; i < size_; ++i)
            if (entries_[i].id == id)
                return i;
        return size_;
    }

    std::array<ItemAttributeSpec, capacity> entries_{};
    std::size_t size_{};
};

using ItemAttributeTick = std::uint64_t;
using ItemOverrideId = std::uint64_t;

enum class ItemDrainResult { invalid, unchanged, drained, depleted };

// One accumulator per instance/drain job. When that job is not ticked, the
// remainder is retained. Destroying or explicitly refilling the job may reset it.
class ItemDrainAccumulator {
  public:
    explicit constexpr ItemDrainAccumulator(std::uint32_t ticksPerSecond) noexcept
        : ticksPerSecond_(ticksPerSecond) {}
    [[nodiscard]] constexpr std::uint32_t remainder() const noexcept {
        return remainder_;
    }
    constexpr void reset() noexcept {
        remainder_ = 0;
    }

  private:
    friend class ItemInstanceAttributes;
    std::uint32_t ticksPerSecond_;
    std::uint32_t remainder_{};
};

template <class T>
concept ItemAttributeType =
    std::same_as<T, ItemScalar> || std::same_as<T, Vec3> || std::same_as<T, bool>;

// Optional per-entity component, not an allocation on every entity. The world
// owns which instances to tick. This type never acquires an entity/physics lock,
// never emits callbacks from a getter, and has no knowledge of game item IDs.
class ItemInstanceAttributes {
  public:
    static constexpr std::size_t overrideCapacity = 8;

    explicit ItemInstanceAttributes(std::shared_ptr<const ItemAttributeSchema> schema)
        : schema_(std::move(schema)) {
        if (!schema_)
            throw std::invalid_argument("item instance requires an attribute schema");
        const auto entries = schema_->entries();
        for (std::size_t i = 0; i < entries.size(); ++i)
            values_[i] = entries[i].defaultValue;
    }

    [[nodiscard]] const ItemAttributeSchema &schema() const noexcept {
        return *schema_;
    }
    [[nodiscard]] ItemAttributeTick tick() const noexcept {
        return tick_;
    }
    [[nodiscard]] bool has_overrides() const noexcept {
        return overrideCount_ != 0;
    }

    [[nodiscard]] std::optional<ItemAttributeValue> base(ItemAttributeId id) const noexcept {
        const auto index = schema_->index_of(id);
        if (index == schema_->size_)
            return std::nullopt;
        return values_[index];
    }

    [[nodiscard]] std::optional<ItemAttributeValue> effective(ItemAttributeId id) const noexcept {
        const auto index = schema_->index_of(id);
        if (index == schema_->size_)
            return std::nullopt;
        return effective_at(index);
    }

    template <ItemAttributeType T>
    [[nodiscard]] std::optional<T> base(ItemAttributeId id) const noexcept {
        return typed<T>(base(id));
    }

    template <ItemAttributeType T>
    [[nodiscard]] std::optional<T> effective(ItemAttributeId id) const noexcept {
        return typed<T>(effective(id));
    }

    [[nodiscard]] std::optional<ItemAttributeRange>
    scalar_range(ItemAttributeId id) const noexcept {
        const auto index = schema_->index_of(id);
        return scalar_range_at(index);
    }

    [[nodiscard]] bool set(ItemAttributeId id, ItemAttributeValue value) noexcept {
        const auto index = schema_->index_of(id);
        if (index == schema_->size_ || !schema_->entries_[index].accepts(value))
            return false;
        values_[index] = value;
        return true;
    }

    [[nodiscard]] bool can_spend(ItemAttributeId id, std::uint64_t amount) const noexcept {
        const auto index = schema_->index_of(id);
        const auto range = scalar_range_at(index);
        return range && schema_->entries_[index].spendable && amount <= remaining(*range);
    }

    // Exact debits do not silently clamp. Drain, below, is explicitly saturating.
    [[nodiscard]] bool spend(ItemAttributeId id, std::uint64_t amount) noexcept {
        const auto index = schema_->index_of(id);
        const auto range = scalar_range_at(index);
        if (!range || !schema_->entries_[index].spendable || amount > remaining(*range))
            return false;
        debit_at(index, range->current, amount);
        return true;
    }

    [[nodiscard]] std::optional<ItemOverrideId>
    add_override(ItemAttributeId id, ItemAttributeValue value, ItemAttributeTick startTick,
                 ItemAttributeTick duration, std::int32_t priority = 0) noexcept {
        const auto index = schema_->index_of(id);
        constexpr auto maxTick = std::numeric_limits<ItemAttributeTick>::max();
        if (index == schema_->size_ || !duration || startTick < tick_ ||
            duration > maxTick - startTick || overrideCount_ == overrideCapacity ||
            sequence_ == std::numeric_limits<ItemOverrideId>::max())
            return std::nullopt;
        const auto &entry = schema_->entries_[index];
        if (entry.spendable || !entry.accepts(value))
            return std::nullopt;
        ++sequence_;
        overrides_[overrideCount_++] = {index,    value,    startTick, startTick + duration,
                                        priority, sequence_};
        return sequence_;
    }

    [[nodiscard]] bool remove_override(ItemOverrideId id) noexcept {
        for (std::size_t i = 0; i < overrideCount_; ++i)
            if (overrides_[i].sequence == id) {
                overrides_[i] = overrides_[--overrideCount_];
                return true;
            }
        return false;
    }

    // Process expiry before resolving this tick's actions. Crossing a deadline
    // discards an overlay, never writes an old snapshot into the base value.
    [[nodiscard]] bool advance(ItemAttributeTick tick) noexcept {
        if (tick < tick_)
            return false;
        tick_ = tick;
        for (std::size_t i = 0; i < overrideCount_;)
            if (overrides_[i].end <= tick_)
                overrides_[i] = overrides_[--overrideCount_];
            else
                ++i;
        return true;
    }

    // A world can index just the due instances without polling inactive items.
    [[nodiscard]] std::optional<ItemAttributeTick> next_override_transition() const noexcept {
        std::optional<ItemAttributeTick> next;
        for (std::size_t i = 0; i < overrideCount_; ++i) {
            const auto &entry = overrides_[i];
            const auto candidate = entry.start > tick_ ? entry.start : entry.end;
            if (!next || candidate < *next)
                next = candidate;
        }
        return next;
    }

    [[nodiscard]] ItemDrainResult drain(ItemAttributeId resourceId, ItemAttributeId rateId,
                                        ItemDrainAccumulator &accumulator) noexcept {
        const auto resource = schema_->index_of(resourceId);
        const auto rateIndex = schema_->index_of(rateId);
        const auto range = scalar_range_at(resource);
        if (!range || rateIndex == schema_->size_ || resource == rateIndex ||
            !schema_->entries_[resource].spendable || !accumulator.ticksPerSecond_ ||
            schema_->entries_[resource].decimalPlaces != schema_->entries_[rateIndex].decimalPlaces)
            return ItemDrainResult::invalid;
        const auto *rate = std::get_if<ItemScalar>(&effective_at(rateIndex));
        if (!rate || rate->raw < 0)
            return ItemDrainResult::invalid;

        const auto available = remaining(*range);
        if (available == 0 || rate->raw == 0)
            return ItemDrainResult::unchanged;
        const auto numerator = static_cast<std::uint64_t>(rate->raw) + accumulator.remainder_;
        const auto debit = numerator / accumulator.ticksPerSecond_;
        if (debit != 0)
            debit_at(resource, range->current, std::min(debit, available));
        if (debit >= available) {
            accumulator.reset();
            return ItemDrainResult::depleted; // Exactly one crossing, not every empty tick.
        }
        accumulator.remainder_ =
            static_cast<std::uint32_t>(numerator % accumulator.ticksPerSecond_);
        return debit ? ItemDrainResult::drained : ItemDrainResult::unchanged;
    }

  private:
    friend class WorldPlay;
    // Translate absolute override deadlines between two independent simulation
    // clocks while retaining order, values, and the original fractional drain.
    [[nodiscard]] std::optional<ItemInstanceAttributes> copy_at(
        std::shared_ptr<const ItemAttributeSchema> target,
        ItemAttributeTick sourceTick, ItemAttributeTick targetTick) const noexcept {
        if (!target || sourceTick < tick_ || target->entries().size() != schema_->entries().size())
            return {};
        // Compare contracts, not schema pointer identity: separate worlds are
        // allowed to independently register the same authored catalog.
        for (std::size_t i = 0; i < schema_->entries().size(); ++i) {
            const auto &a = schema_->entries()[i];
            const auto &b = target->entries()[i];
            if (a.id != b.id || a.key != b.key || a.decimalPlaces != b.decimalPlaces ||
                a.spendable != b.spendable || a.unit != b.unit ||
                a.scalarRange.minimum != b.scalarRange.minimum ||
                a.scalarRange.maximum != b.scalarRange.maximum ||
                a.vectorBounds.has_value() != b.vectorBounds.has_value() ||
                (a.vectorBounds && (a.vectorBounds->min != b.vectorBounds->min ||
                                    a.vectorBounds->max != b.vectorBounds->max)) ||
                !b.accepts(values_[i]))
                return {};
        }
        auto result = *this;
        result.schema_ = std::move(target);
        (void)result.advance(sourceTick);
        for (std::size_t i = 0; i < result.overrideCount_; ++i) {
            auto &entry = result.overrides_[i];
            const auto remaining = entry.end - sourceTick;
            if (remaining > std::numeric_limits<ItemAttributeTick>::max() - targetTick)
                return {};
            entry.start = targetTick + (entry.start > sourceTick ? entry.start - sourceTick : 0U);
            entry.end = targetTick + remaining;
        }
        result.tick_ = targetTick;
        return result;
    }

    struct Override {
        std::size_t index{};
        ItemAttributeValue value;
        ItemAttributeTick start{}, end{};
        std::int32_t priority{};
        ItemOverrideId sequence{};
    };

    [[nodiscard]] const ItemAttributeValue &effective_at(std::size_t index) const noexcept {
        const Override *winner = nullptr;
        for (std::size_t i = 0; i < overrideCount_; ++i) {
            const auto &entry = overrides_[i];
            if (entry.index != index || entry.start > tick_ || entry.end <= tick_)
                continue;
            if (!winner || entry.priority > winner->priority ||
                (entry.priority == winner->priority && entry.sequence > winner->sequence))
                winner = &entry;
        }
        return winner ? winner->value : values_[index];
    }

    [[nodiscard]] std::optional<ItemAttributeRange>
    scalar_range_at(std::size_t index) const noexcept {
        if (index == schema_->size_)
            return std::nullopt;
        if (const auto *raw = std::get_if<ItemScalar>(&values_[index])) {
            auto range = schema_->entries_[index].scalarRange;
            range.current = raw->raw;
            return range;
        }
        return std::nullopt;
    }

    // Call only after comparing amount with the available balance.
    void debit_at(std::size_t index, std::int32_t current, std::uint64_t amount) noexcept {
        values_[index] = ItemScalar{static_cast<std::int32_t>(static_cast<std::int64_t>(current) -
                                                              static_cast<std::int64_t>(amount))};
    }

    template <ItemAttributeType T>
    [[nodiscard]] static std::optional<T>
    typed(const std::optional<ItemAttributeValue> &value) noexcept {
        if (value)
            if (const auto *found = std::get_if<T>(&*value))
                return *found;
        return std::nullopt;
    }

    [[nodiscard]] static constexpr std::uint64_t
    remaining(const ItemAttributeRange &range) noexcept {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(range.current) - range.minimum);
    }

    std::shared_ptr<const ItemAttributeSchema> schema_;
    std::array<ItemAttributeValue, ItemAttributeSchema::capacity> values_{};
    std::array<Override, overrideCapacity> overrides_{};
    std::size_t overrideCount_{};
    ItemAttributeTick tick_{};
    ItemOverrideId sequence_{};
};

} // namespace birch
