#include "birch/chunk_streamer.hpp"
#include "birch/garden.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <span>
#include <stdexcept>

namespace {
using namespace birch;
constexpr WorldBounds bounds{{0, 0, 0}, {1024, 128, 1024}};
constexpr CellCoord crossroads{512, 24, 512};
constexpr auto gardenColumn = columnOf(crossroads);

void check(bool pass, const char *message) {
    if (!pass) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::size_t fill(ChunkStreamer &stream) {
    std::size_t loaded = 0;
    while (const auto request = stream.takeRequest()) {
        check(stream.markResident(*request), "complete live request");
        ++loaded;
    }
    return loaded;
}

void groupedDemand() {
    constexpr WorldBounds signedBounds{{-4096, 0, -4096}, {4096, 512, 4096}};
    ChunkStreamer region(signedBounds, {1, 12, 16, 256});
    (void)region.moveObserver({-1, 1, 0});
    const auto window = region.prefetch_window();
    check(window && window->min == ColumnCoord{-16, -12} && window->max == ColumnCoord{12, 16},
          "align negative coordinates to the containing region");
    const auto center = region.takeRequest();
    check(center && center->column == ColumnCoord{-1, 0}, "ready column wins over region origin");
    (void)region.moveObserver({-200, 1, 193});
    check(region.accepts(*center), "issued ticket survives a move within a region");
    const auto next = region.takeRequest();
    check(next && next->column == ColumnCoord{-4, 3}, "ready ring tracks the observer inside a region");
    region.abandon(*next);
    region.abandon(*center);
    check(fill(region) == 784, "region plus radius");
    check(region.defer_optional({-1, 0}, 1), "shed optional column under pressure");
    (void)region.moveObserver({-1, 1, 0});
    check(fill(region) == 1, "restore a previously shed column when collision requires it");
    check(region.defer_optional({-4, 2}, 1), "warmup candidate can be shed");
    (void)region.moveObserver({-2, 1, 64}, {}, 4);
    check(fill(region) == 1, "spawn inside same region recovers warmup demand");
    (void)region.moveObserver({0, 1, -1});
    check(fill(region) == 208, "diagonal crosses two region edges");
    check(region.moveObserver({-1, 1, 0}).empty() && fill(region) == 0, "no diagonal backtrack churn");
    ChunkStreamer world({{0, 0, 0}, {2880, 576, 2880}}, {1, 44, 50, 256});
    (void)world.moveObserver({0, 0, 0});
    check(fill(world) == 2025, "bounded whole-world demand");
    check(world.moveObserver({2879, 0, 2879}).empty() && !world.takeRequest(), "opposite clipped corner");
    for (auto invalid : {StreamRadii{1, 4, 6, 96}, StreamRadii{1, 64, 73, 256}}) {
        bool rejected = false;
        try { ChunkStreamer bad(bounds, invalid); }
        catch (const std::invalid_argument &) { rejected = true; }
        check(rejected, "reject invalid region configuration");
    }
}

void demandCounts() {
    ChunkStreamer axis(bounds);
    check(axis.moveObserver(crossroads).empty() && axis.pendingCount() == 81, "initial square");
    check(fill(axis) == 81, "initial resident columns");
    check(axis.moveObserver({576, 24, 512}).empty() && fill(axis) == 9, "cardinal adds nine");

    ChunkStreamer party(bounds, {0,1,1});
    const std::array companions{ColumnCoord{2,2}, ColumnCoord{2,2}};
    (void)party.moveObserver(crossroads, companions);
    check(fill(party) == 18 && party.resident({2,2}) && party.resident(gardenColumn),
          "separated actors request both neighborhoods, never the corridor between them");
    check(party.moveObserver(crossroads).size() == 9 && !party.resident({2,2}),
          "detaching the companion retires only that neighborhood");

    ChunkStreamer spread(bounds, {0, 0, 0});
    std::array<ColumnCoord, ChunkStreamer::maxAdditionalObservers + 1> remote{};
    for (std::size_t i = 0; i < remote.size(); ++i)
        remote[i] = {static_cast<std::int64_t>(i), 1};
    const auto supported = std::span{remote}.first(ChunkStreamer::maxAdditionalObservers);
    (void)spread.moveObserver(crossroads, supported);
    check(fill(spread) == supported.size() + 1 && spread.resident(supported.back()),
          "every admitted observer has independent demand");
    bool refused = false;
    try {
        (void)spread.moveObserver(crossroads, remote);
    } catch (const std::invalid_argument &) {
        refused = true;
    }
    check(refused && spread.resident(supported.back()) && spread.pendingCount() == 0,
          "observer overflow refuses without replacing the previous demand");
    check(spread.moveObserver(crossroads).size() == supported.size(), "all remote columns retire");

    ChunkStreamer diagonal(bounds);
    (void)diagonal.moveObserver(crossroads);
    check(fill(diagonal) == 81, "initial diagonal square");
    ChunkStreamer pressure(bounds);
    (void)pressure.moveObserver(crossroads);
    check(fill(pressure) == 81, "initial pressure square");
    check(!pressure.defer_optional({8,8}, 0) && !pressure.defer_optional({10,10}, 3),
          "pressure cannot retire required detail");
    check(pressure.defer_optional({12,12}, 3) && !pressure.resident({12,12}) &&
          !pressure.takeRequest(), "pressure should suppress distant demand until movement");
    check(pressure.moveObserver({576, 24, 576}).empty() && fill(pressure) == 18 &&
          pressure.resident({12,12}), "diagonal adds seventeen plus previously deferred detail");
    check(diagonal.moveObserver({576, 24, 576}).empty() && fill(diagonal) == 17,
          "diagonal adds seventeen");
    check(diagonal.moveObserver(crossroads).empty() && fill(diagonal) == 0,
          "retention ring prevents churn");

    ChunkStreamer boundary(bounds);
    check(!boundary.prefetch_window(), "no debug window before an observer");
    (void)boundary.moveObserver({0, 0, 0});
    const auto cornerWindow = boundary.prefetch_window();
    check(cornerWindow && cornerWindow->min == ColumnCoord{0, 0} &&
          cornerWindow->max == ColumnCoord{5, 5}, "debug window clips at world corner");
    const auto diagonalWindow = diagonal.prefetch_window();
    check(diagonalWindow && diagonalWindow->min == ColumnCoord{4, 4} &&
          diagonalWindow->max == ColumnCoord{13, 13}, "debug window follows observer on backtrack");
    check(fill(boundary) == 25, "prefetch clips to half-open world bounds");
    constexpr WorldBounds signedBounds{{-128, 0, -128}, {64, 128, 64}};
    ChunkStreamer signedWorld(signedBounds, {0, 0, 0});
    (void)signedWorld.moveObserver({-1, 0, -65});
    const auto signedRequest = signedWorld.takeRequest();
    check(signedRequest && signedRequest->column == ColumnCoord{-1, -2}, "signed column math");
}

void lateResults() {
    ChunkStreamer stream(bounds);
    (void)stream.moveObserver(crossroads);
    const auto original = stream.takeRequest();
    const auto next = stream.takeRequest();
    check(original && original->column == gardenColumn, "nearest request starts first");
    check(next && next->column == ColumnCoord{7, 8}, "distance tie uses coordinate");
    check(stream.markResident(*next), "finish second request before first");
    (void)stream.moveObserver({960, 24, 960});
    check(!stream.accepts(*original), "late request rejected after moving far away");
    (void)stream.moveObserver(crossroads);
    const auto replacement = stream.takeRequest();
    check(replacement && replacement->column == original->column &&
              replacement->ticket != original->ticket && !stream.markResident(*original),
          "old completion cannot replace newly dispatched request");
    stream.abandon(*replacement);
    const auto retried = stream.takeRequest();
    check(retried && retried->column == original->column &&
              retried->ticket != replacement->ticket && stream.markResident(*retried),
          "retry gets a new ticket");
}

void inFlightColumnsSurviveABacktrack() {
    ChunkStreamer stream(bounds, {0, 1, 3});
    (void)stream.moveObserver(crossroads);
    const auto inFlight = stream.takeRequest();
    check(inFlight && inFlight->column == gardenColumn, "starts build at center");
    (void)stream.moveObserver({640, 24, 512});
    check(stream.accepts(*inFlight), "keeps started work just outside prefetch");
    (void)stream.moveObserver(crossroads);
    check(stream.markResident(*inFlight), "completes the same ticket on return");

    const auto retry = stream.takeRequest();
    check(retry && retry->column == ColumnCoord{7, 8}, "starts a nearby build");
    (void)stream.moveObserver({640, 24, 512});
    check(stream.accepts(*retry), "keeps failed ticket until the result arrives");
    stream.abandon(*retry);
    check(fill(stream) == 9 && !stream.resident(retry->column),
          "does not restart failed work outside demand");
}

void gardenRoundTrip() {
    ChunkStreamer stream(bounds);
    GardenPlot reference({1, 3, 12, 10}, 6, 0), streamed({1, 3, 12, 10}, 6, 0);
    (void)stream.moveObserver(crossroads);
    check(fill(stream) == 81 && stream.resident(gardenColumn), "garden loaded at crossroads");
    reference.setWatered(0, true, 6);
    streamed.setWatered(0, true, 6);
    const auto retired = stream.moveObserver({960, 24, 960});
    check(std::find(retired.begin(), retired.end(), gardenColumn) != retired.end() &&
              !stream.resident(gardenColumn),
          "garden actually evicted");
    for (GrowthTick t = 7; t <= 30; ++t)
        reference.advanceTo(t);
    (void)stream.moveObserver(crossroads);
    (void)fill(stream);
    check(stream.resident(gardenColumn), "return to crossroads restores residency");
    streamed.advanceTo(30);
    for (std::size_t half = 0; half < 2; ++half)
        for (std::size_t plant = 0; plant < 6; ++plant)
            check(streamed.stage(half, plant) == reference.stage(half, plant), "catch-up parity");
    check(streamed.stage(0, 0) == 6 && streamed.stage(1, 0) == 2, "watered half grows faster");
    streamed.advanceTo(std::numeric_limits<GrowthTick>::max());
    check(streamed.stage(0, 5) == 10 && streamed.stage(1, 5) == 10, "large jump saturates safely");
}
} // namespace

int main() {
    groupedDemand();
    demandCounts();
    lateResults();
    inFlightColumnsSurviveABacktrack();
    gardenRoundTrip();
}
