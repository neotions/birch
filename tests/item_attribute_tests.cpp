#include "birch/item_attributes.hpp"
#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

using namespace birch;

namespace {
constexpr ItemAttributeId durability{42}, other{7};
static_assert(std::is_trivially_copyable_v<ItemAttributes>);
static_assert(std::is_nothrow_copy_assignable_v<ItemAttributes>);
} // namespace

TEST(ItemAttributes, InstancesAndPreparedChangesAreIndependentValues) {
    ItemAttributes prototype;
    ASSERT_TRUE(prototype.define(durability, {0, 20, 20}));
    auto first = prototype, second = prototype;
    auto pending = first;
    ASSERT_TRUE(pending.spend(durability, 1));
    EXPECT_EQ(first.get(durability)->current, 20);
    EXPECT_EQ(second.get(durability)->current, 20);
    first = pending; // Only the transaction owner chooses when to commit.
    for (int n = 19; n > 0; --n) {
        EXPECT_EQ(first.get(durability)->current, n);
        EXPECT_TRUE(first.can_spend(durability, 1));
        ASSERT_TRUE(first.spend(durability, 1));
    }
    EXPECT_FALSE(first.can_spend(durability, 1));
    EXPECT_FALSE(first.spend(durability, 1));
    EXPECT_EQ(first.get(durability)->current, 0);
    EXPECT_EQ(second.get(durability)->current, 20);
}

TEST(ItemAttributes, InvalidDefinitionsAndUnknownIdsNeverCreateOrReplaceState) {
    ItemAttributes a;
    EXPECT_FALSE(a.define(durability, {4, -4, 0}));
    EXPECT_FALSE(a.define(durability, {0, 20, -1}));
    EXPECT_FALSE(a.define(durability, {0, 20, 21}));
    EXPECT_EQ(a.size(), 0U);
    EXPECT_TRUE(a.entries().empty());
    EXPECT_EQ(a.get(durability), nullptr);
    EXPECT_FALSE(a.set(durability, 0));
    EXPECT_FALSE(a.spend(durability, 0));
    EXPECT_FALSE(a.can_spend(durability, 0));
    ASSERT_TRUE(a.define(durability, {0, 20, 14}));
    EXPECT_FALSE(a.define(durability, {5, 10, 7}));
    ASSERT_EQ(a.entries().size(), 1U);
    EXPECT_EQ(a.entries()[0].id, durability);
    EXPECT_EQ(a.entries()[0].range.minimum, 0);
    EXPECT_EQ(a.entries()[0].range.maximum, 20);
    EXPECT_EQ(a.entries()[0].range.current, 14);
}

TEST(ItemAttributes, LimitsAreInclusiveAndAmountsRespectNonzeroMinima) {
    ItemAttributes a;
    ASSERT_TRUE(a.define(other, {-4, 5, -1}));
    EXPECT_TRUE(a.can_spend(other, 3));
    EXPECT_FALSE(a.spend(other, 4));
    EXPECT_EQ(a.get(other)->current, -1);
    ASSERT_TRUE(a.spend(other, 3));
    EXPECT_EQ(a.get(other)->current, -4);
    EXPECT_FALSE(a.spend(other, 1));
    EXPECT_TRUE(a.spend(other, 0));
    EXPECT_TRUE(a.set(other, 5u));
    EXPECT_FALSE(a.set(other, 6));
    EXPECT_EQ(a.get(other)->current, 5);
    EXPECT_FALSE(a.set(other, -5));
    EXPECT_TRUE(a.set(other, -4));
    ASSERT_TRUE(a.define(durability, {11, 11, 11}));
    EXPECT_TRUE(a.set(durability, 11));
    EXPECT_TRUE(a.spend(durability, 0));
    EXPECT_FALSE(a.spend(durability, 1));
}

TEST(ItemAttributes, FullWidthRangeCannotWrapOnSetOrSpend) {
    using I32 = std::numeric_limits<std::int32_t>;
    using I64 = std::numeric_limits<std::int64_t>;
    using U64 = std::numeric_limits<std::uint64_t>;
    ItemAttributes a;
    ASSERT_TRUE(a.define(other, {I32::min(), I32::max(), I32::max()}));
    EXPECT_FALSE(a.set(other, U64::max())); // Must not silently narrow to -1.
    EXPECT_FALSE(a.set(other, I64::min()));
    EXPECT_FALSE(a.set(other, I64::max()));
    EXPECT_FALSE(a.spend(other, U64::max()));
    EXPECT_EQ(a.get(other)->current, I32::max());
    constexpr auto wholeRange = static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max());
    EXPECT_FALSE(a.can_spend(other, wholeRange + 1));
    EXPECT_TRUE(a.can_spend(other, wholeRange));
    ASSERT_TRUE(a.spend(other, wholeRange));
    EXPECT_EQ(a.get(other)->current, I32::min());
    EXPECT_FALSE(a.spend(other, 1));
}

TEST(ItemAttributes, CapacityIsExplicitAndCannotAliasAnExistingId) {
    ItemAttributes a;
    for (std::size_t i = 0; i < ItemAttributes::capacity; ++i)
        ASSERT_TRUE(a.define({static_cast<std::uint16_t>(i)}, {0, 9, static_cast<std::int32_t>(i)}));
    EXPECT_EQ(a.size(), ItemAttributes::capacity);
    EXPECT_FALSE(a.define({std::numeric_limits<std::uint16_t>::max()}, {0, 1, 1}));
    EXPECT_EQ(a.get({std::numeric_limits<std::uint16_t>::max()}), nullptr);
    EXPECT_FALSE(a.define({0}, {0, 20, 20}));
    for (const auto &entry : a.entries())
        EXPECT_EQ(entry.range.current, static_cast<std::int32_t>(entry.id.value));
}
