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
    constexpr auto wholeRange =
        static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max());
    EXPECT_FALSE(a.can_spend(other, wholeRange + 1));
    EXPECT_TRUE(a.can_spend(other, wholeRange));
    ASSERT_TRUE(a.spend(other, wholeRange));
    EXPECT_EQ(a.get(other)->current, I32::min());
    EXPECT_FALSE(a.spend(other, 1));
}

TEST(ItemAttributes, CapacityIsExplicitAndCannotAliasAnExistingId) {
    ItemAttributes a;
    for (std::size_t i = 0; i < ItemAttributes::capacity; ++i)
        ASSERT_TRUE(
            a.define({static_cast<std::uint16_t>(i)}, {0, 9, static_cast<std::int32_t>(i)}));
    EXPECT_EQ(a.size(), ItemAttributes::capacity);
    EXPECT_FALSE(a.define({std::numeric_limits<std::uint16_t>::max()}, {0, 1, 1}));
    EXPECT_EQ(a.get({std::numeric_limits<std::uint16_t>::max()}), nullptr);
    EXPECT_FALSE(a.define({0}, {0, 20, 20}));
    for (const auto &entry : a.entries())
        EXPECT_EQ(entry.range.current, static_cast<std::int32_t>(entry.id.value));
}

namespace {
constexpr ItemAttributeId charge{21}, burnRate{22}, enabled{23}, tint{24};
constexpr ItemAttributeId missing{999};

std::shared_ptr<const ItemAttributeSchema> example_schema() {
    return ItemAttributeSchema::create({
        ItemAttributeSpec::scalar(charge, "test:charge", {0, 20000, 20000}, 3, true, "units"),
        ItemAttributeSpec::scalar(burnRate, "test:rate", {0, 1000, 100}, 3, false, "units/s"),
        ItemAttributeSpec::boolean(enabled, "test:enabled", false),
        ItemAttributeSpec::vector(tint, "test:tint", {1.F, 0.7F, 0.3F}, Aabb{{}, {2.F, 2.F, 2.F}}),
    });
}
} // namespace

TEST(ItemInstanceAttributes, SchemaSharesMetadataNotMutableValues) {
    const auto definition = example_schema();
    ItemInstanceAttributes first(definition), second(definition);
    EXPECT_EQ(&first.schema(), definition.get());
    EXPECT_EQ(definition->find("test:charge"), definition->find(charge));
    EXPECT_EQ(definition->find(charge)->decimalPlaces, 3);
    EXPECT_EQ(first.base<bool>(enabled), false);
    EXPECT_FALSE(first.base<bool>(missing));
    EXPECT_FALSE(first.base<Vec3>(enabled));

    EXPECT_TRUE(first.set(enabled, true));
    EXPECT_TRUE(first.set(tint, Vec3{2.F, 1.F, 0.F}));
    EXPECT_TRUE(first.can_spend(charge, 1800));
    EXPECT_FALSE(first.can_spend(charge, 20001));
    EXPECT_FALSE(first.can_spend(burnRate, 1));
    EXPECT_TRUE(first.spend(charge, 1800));
    EXPECT_EQ(first.base<ItemScalar>(charge), ItemScalar{18200});
    EXPECT_EQ(second.base<ItemScalar>(charge), ItemScalar{20000});
    EXPECT_EQ(first.scalar_range(charge)->maximum, 20000);
    EXPECT_EQ(second.base<bool>(enabled), false);
    EXPECT_FALSE(first.set(tint, Vec3{3.F, 1.F, 0.F}));
    EXPECT_FALSE(first.set(enabled, ItemScalar{1}));
    EXPECT_FALSE(first.set(tint, Vec3{std::numeric_limits<float>::quiet_NaN(), 0.F, 0.F}));
    EXPECT_FALSE(first.set(charge, ItemScalar{-1}));
    EXPECT_FALSE(first.spend(burnRate, 1)); // A rate is scalar, not a spendable balance.
    EXPECT_FALSE(first.spend(charge, std::numeric_limits<std::uint64_t>::max()));
}

TEST(ItemInstanceAttributes, InvalidSchemaDoesNotProduceAnInstance) {
    const auto spec = ItemAttributeSpec::boolean(enabled, "test:enabled", false);
    EXPECT_THROW((void)ItemAttributeSchema::create({spec, spec}), std::invalid_argument);
    EXPECT_THROW((void)ItemAttributeSchema::create(
                     {spec, ItemAttributeSpec::boolean(tint, "test:enabled", true)}),
                 std::invalid_argument);
    EXPECT_THROW(
        (void)ItemAttributeSchema::create({ItemAttributeSpec::boolean(enabled, "enabled", false)}),
        std::invalid_argument);
    EXPECT_THROW((void)ItemAttributeSchema::create(
                     {ItemAttributeSpec::scalar(charge, "test:charge", {0, 2, 3})}),
                 std::invalid_argument);
    EXPECT_THROW((void)ItemAttributeSchema::create(
                     {ItemAttributeSpec::scalar(charge, "test:charge", {0, 2, 1}, 7)}),
                 std::invalid_argument);
    EXPECT_THROW((void)ItemAttributeSchema::create({ItemAttributeSpec::vector(
                     tint, "test:tint", {std::numeric_limits<float>::infinity(), 0.F, 0.F})}),
                 std::invalid_argument);
}

TEST(ItemInstanceAttributes, TemporaryOverridesUseHalfOpenTicksPriorityAndLatestApplication) {
    ItemInstanceAttributes attrs(example_schema());
    ASSERT_TRUE(attrs.advance(10));
    const auto low = attrs.add_override(burnRate, ItemScalar{250}, 10, 40, 1);
    const auto high = attrs.add_override(burnRate, ItemScalar{500}, 10, 15, 3);
    const auto next = attrs.add_override(burnRate, ItemScalar{600}, 12, 8, 3);
    ASSERT_TRUE(low && high && next);
    EXPECT_TRUE(attrs.has_overrides());
    EXPECT_EQ(attrs.next_override_transition(), 12U);
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{500});
    EXPECT_TRUE(attrs.set(burnRate, ItemScalar{150}));

    ASSERT_TRUE(attrs.advance(12));
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{600});
    ASSERT_TRUE(attrs.advance(20));
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{500});
    EXPECT_TRUE(attrs.remove_override(*high));
    EXPECT_FALSE(attrs.remove_override(*high));
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{250});
    ASSERT_TRUE(attrs.advance(50));
    EXPECT_FALSE(attrs.has_overrides());
    EXPECT_FALSE(attrs.next_override_transition());
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{150});
    EXPECT_FALSE(attrs.advance(49));

    EXPECT_FALSE(attrs.add_override(charge, ItemScalar{1}, 50, 1)); // Never fake a balance.
    EXPECT_FALSE(attrs.add_override(tint, true, 50, 1));
    EXPECT_FALSE(attrs.add_override(enabled, true, 50, 0));
    EXPECT_FALSE(attrs.add_override(enabled, true, 49, 2));
    EXPECT_FALSE(
        attrs.add_override(enabled, true, std::numeric_limits<ItemAttributeTick>::max(), 1));
    for (std::size_t n = 0; n < ItemInstanceAttributes::overrideCapacity; ++n)
        EXPECT_TRUE(attrs.add_override(enabled, true, 50, 1));
    EXPECT_FALSE(attrs.add_override(enabled, false, 50, 1));
    EXPECT_EQ(attrs.effective<bool>(enabled), true);
    ASSERT_TRUE(attrs.advance(51));
    EXPECT_EQ(attrs.effective<bool>(enabled), false);
}

TEST(ItemInstanceAttributes, DecimalDrainIsExactAndDepletionIsNotRepeated) {
    ItemInstanceAttributes attrs(example_schema());
    ItemDrainAccumulator accumulator{120};
    for (int i = 0; i < 2160; ++i) {
        const auto result = attrs.drain(charge, burnRate, accumulator);
        EXPECT_TRUE(result == ItemDrainResult::unchanged || result == ItemDrainResult::drained);
    }
    EXPECT_EQ(attrs.base<ItemScalar>(charge), ItemScalar{18200});
    EXPECT_EQ(accumulator.remainder(), 0U);
    for (int i = 2160; i < 23999; ++i)
        EXPECT_NE(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::depleted);
    EXPECT_EQ(attrs.base<ItemScalar>(charge), ItemScalar{1});
    EXPECT_EQ(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::depleted);
    EXPECT_EQ(attrs.base<ItemScalar>(charge), ItemScalar{0});
    EXPECT_EQ(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::unchanged);
    EXPECT_EQ(attrs.drain(charge, enabled, accumulator), ItemDrainResult::invalid);
    ItemDrainAccumulator invalid{0};
    EXPECT_EQ(attrs.drain(charge, burnRate, invalid), ItemDrainResult::invalid);
}

TEST(ItemInstanceAttributes, TemporaryRateChangesKeepRemainderAndNeverRefundSpentCharge) {
    ItemInstanceAttributes attrs(example_schema());
    ItemDrainAccumulator accumulator{120};
    ASSERT_TRUE(attrs.add_override(burnRate, ItemScalar{200}, 1, 1));
    ASSERT_TRUE(attrs.add_override(tint, Vec3{0.2F, 1.F, 1.F}, 1, 2));
    EXPECT_EQ(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::unchanged);
    EXPECT_EQ(accumulator.remainder(), 100U);
    ASSERT_TRUE(attrs.advance(1));
    EXPECT_EQ(attrs.effective<Vec3>(tint), (Vec3{0.2F, 1.F, 1.F}));
    EXPECT_EQ(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::drained);
    EXPECT_EQ(attrs.base<ItemScalar>(charge), ItemScalar{19998});
    EXPECT_EQ(accumulator.remainder(), 60U);
    ASSERT_TRUE(attrs.advance(2));
    EXPECT_EQ(attrs.effective<ItemScalar>(burnRate), ItemScalar{100});
    EXPECT_EQ(attrs.drain(charge, burnRate, accumulator), ItemDrainResult::drained);
    EXPECT_EQ(attrs.base<ItemScalar>(charge), ItemScalar{19997});
    EXPECT_EQ(accumulator.remainder(), 40U);
    ASSERT_TRUE(attrs.advance(3));
    EXPECT_EQ(attrs.effective<Vec3>(tint), attrs.base<Vec3>(tint));
}
