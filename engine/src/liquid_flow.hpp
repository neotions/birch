#pragma once

#include "birch/column_runtime.hpp"
#include "section_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <set>

namespace birch::detail {

// A bounded source-fed fill over an immutable terrain domain plus explicit gates.
// Solving independently of streamed columns makes the session state stable
// across eviction and keeps the outcome independent of worker completion order.
class LiquidFlow {
  public:
    explicit LiquidFlow(const WorldDefinition &definition)
        : definition_(definition), source_(definition.liquid_source()) {
        restart();
    }

    void advance() {
        if (frontier_.empty())
            return;
        const auto previousEnd = flowEnd_;
        const auto previousOutlet = outlet_;
        // The same amount of work can be performed per fixed tick during replay.
        for (int i = 0; i < workPerStep && !frontier_.empty(); ++i) {
            const auto cell = frontier_.front();
            frontier_.pop_front();
            queued_.erase(cell);
            ++visits_;
            const auto below = offset(cell, {0, -1, 0});
            const auto destination = space(below);
            if (destination != LiquidSpace::blocked) {
                visit(cell, below, destination, maxRun);
                continue;
            }
            const auto remaining = water_.at(cell).remaining;
            if (!remaining)
                continue;
            for (const auto direction : horizontal) {
                const auto next = offset(cell, direction);
                visit(cell, next, space(next), remaining - 1);
            }
        }
        for (const auto section : dirty_)
            rebuild(section);
        dirty_.clear();
        if (flowEnd_ != previousEnd || outlet_ != previousOutlet)
            rebuild_fleck_path();
    }

    bool set_gates(std::span<const CellCoord> closed) {
        if (closed.size() > maxGates || !source_)
            return false;
        std::set<CellCoord> staged;
        for (const auto cell : closed) {
            if (definition_.liquid_space(cell) != LiquidSpace::flowable)
                return false;
            staged.insert(cell);
        }
        if (staged == gates_)
            return false;
        gates_.swap(staged);
        restart();
        return true;
    }

    bool set_gate(CellCoord cell, bool closed) {
        if (!source_ || definition_.liquid_space(cell) != LiquidSpace::flowable ||
            closed == gates_.contains(cell) || (closed && gates_.size() == maxGates))
            return false;
        if (closed)
            gates_.insert(cell);
        else
            gates_.erase(cell);
        restart();
        return true;
    }

    [[nodiscard]] std::optional<MaterialId> material_at(CellCoord cell) const {
        if (source_ && water_.contains(cell))
            return source_->material;
        return {};
    }

    [[nodiscard]] std::optional<float> surface_at(CellCoord cell) const {
        if (!source_ || !water_.contains(cell))
            return {};
        while (water_.contains(offset(cell, {0, 1, 0})))
            ++cell.y;
        return (static_cast<float>(cell.y) + surfaceFraction) * kWorldVoxelSize;
    }

    [[nodiscard]] LiquidSample sample(CellCoord cell, float localY) const {
        const auto at = water_.find(cell);
        if (at == water_.end())
            return {};
        const auto fraction = fill_at(cell);
        if (localY >= fraction)
            return {};
        if (falling_at(cell))
            return {LiquidKind::falling, fraction, 0.F, {0, -1, 0}};

        // A supported landing under a sheet has its own shallow surface.
        // Never turn the incoming shaft into metres of swimming depth.
        Vec3 flow{};
        for (const auto d : horizontal) {
            const auto next = water_.find(offset(cell, d));
            if (next != water_.end() && next->second.parent == cell)
                flow = flow + Vec3{static_cast<float>(d.x), 0, static_cast<float>(d.z)};
        }
        if (lengthSquared(flow) == 0.F && at->second.parent.y == cell.y) {
            const auto parent = at->second.parent;
            flow = {static_cast<float>(cell.x - parent.x), 0, static_cast<float>(cell.z - parent.z)};
        }
        const auto pooled = std::max(0.F, surfaceFraction - localY) * kWorldVoxelSize;
        return {LiquidKind::supportedFlow, fraction, pooled,
                lengthSquared(flow) > 0.F ? normalized(flow) : flow};
    }

    template <class Resident>
    std::size_t append(std::vector<DrawVertex> &out, double seconds, Resident resident) const {
        std::size_t accents = 0;
        for (const auto &[key, section] : sections_) {
            const CellCoord origin{key.x * kSectionSize, key.y * kSectionSize, key.z * kSectionSize};
            if (!resident(columnOf(origin)))
                continue;
            out.insert(out.end(), section.vertices.begin(), section.vertices.end());
        }
        // Draw after the base surfaces. These short streaks stay on the exact
        // exposed falling faces; no detached game-authored waterfall geometry.
        if (!std::isfinite(seconds) || seconds < 0.F)
            return 0;
        std::size_t splashes = 0;
        for (const auto &[key, section] : sections_) {
            const CellCoord origin{key.x * kSectionSize, key.y * kSectionSize, key.z * kSectionSize};
            if (!resident(columnOf(origin)))
                continue;
            for (const auto &impact : section.impacts) {
                if (splashes == maxSplashes)
                    break;
                append_splash(out, impact, seconds);
                ++splashes;
            }
            for (const auto &accent : section.accents) {
                if (accents == 96)
                    break;
                ++accents;
                const auto phase = seconds * 2.8 + accent.phase;
                const auto progress = static_cast<float>(phase - std::floor(phase));
                const auto center = accent.top + Vec3{0, -accent.height * (.20F + .60F * progress), 0};
                const auto horizontalSpan = Vec3{accent.normal.z, 0, -accent.normal.x} * .013F;
                const auto verticalSpan = Vec3{0, accent.height * .14F, 0};
                const auto edge = std::min({1.F, progress * 5.F, (1.F - progress) * 5.F});
                const auto tint = Color{.63F, .83F, .92F, .38F * edge};
                const std::array vertices{center - horizontalSpan - verticalSpan,
                                          center + horizontalSpan - verticalSpan,
                                          center + horizontalSpan + verticalSpan,
                                          center - horizontalSpan + verticalSpan};
                for (const auto index : kTriangleCorners)
                    out.push_back({vertices[index], accent.normal, tint});
            }
        }
        return splashes;
    }

    template <class Resident>
    void append_flecks(std::vector<DrawVertex> &out, double seconds, Resident resident) const {
        if (definition_.water_motion() || fleckPath_.empty() || !std::isfinite(seconds) || seconds < 0)
            return;
        constexpr Color pale{.82F, .91F, .83F, .86F};
        // Flecks use diffuse lighting on the existing translucent pass.
        constexpr Vec3 normal{0, .82F, -.57F};
        constexpr std::size_t maxFlecks = 24;
        const float duration = fleckPath_.back().end;
        const auto count = std::min(maxFlecks, static_cast<std::size_t>(std::ceil(duration / 1.05F)));
        for (std::size_t i = 0; i < count; ++i) {
            const double delay = duration * static_cast<double>(i) / static_cast<double>(count);
            const float phase = static_cast<float>(std::fmod(seconds + delay, duration));
            const auto segment = std::upper_bound(fleckPath_.begin(), fleckPath_.end(), phase,
                [](float time, const FleckSegment &piece) { return time < piece.end; });
            if (segment == fleckPath_.end())
                continue;
            const float start = segment == fleckPath_.begin() ? 0.F : (segment - 1)->end;
            const float t = (phase - start) / (segment->end - start);
            const auto span = segment->to - segment->from;
            const auto center = segment->from + span * t;
            const auto cells = center / kWorldVoxelSize;
            const CellCoord at{static_cast<std::int64_t>(std::floor(cells.x)),
                               static_cast<std::int64_t>(std::floor(cells.y)),
                               static_cast<std::int64_t>(std::floor(cells.z))};
            if (!resident(columnOf(at)))
                continue;

            auto tint = pale;
            tint.a *= std::min({1.F, phase / .45F, (duration - phase) / .90F});
            const auto heading = span.x != 0.F || span.z != 0.F
                                     ? normalized(Vec3{span.x, 0, span.z}) : Vec3{0, 0, 1};
            // Short, low-contrast dashes read as a current at standing height;
            // keep them within one wet voxel's width at bends and drops.
            const auto tip = heading * (.084F + .009F * static_cast<float>(i % 3));
            const auto side = Vec3{heading.z, 0, -heading.x} * .040F;
            const std::array corners{center - tip, center + side, center + tip, center - side};
            for (const auto index : kTriangleCorners)
                out.push_back({corners[index], normal, tint});
        }
    }

    void enable_flow_sounds() {
        collectFlowSounds_ = true;
        if (flowEnd_)
            rebuild_fleck_path();
    }

    [[nodiscard]] std::span<const SoundSource> flow_sounds() const noexcept {
        return std::span{flowSounds_}.first(flowSoundCount_);
    }

    void add_stats(ColumnRuntimeStats &stats) const noexcept {
        stats.liquid_cells = water_.size();
        stats.liquid_frontier = frontier_.size();
        stats.liquid_visits = visits_;
        stats.liquid_remeshes = remeshes_;
        stats.liquid_reached_receiver = outlet_.has_value();
    }

  private:
    static constexpr unsigned maxRun = 24;
    static constexpr int workPerStep = 12;
    static constexpr std::size_t maxCells = 2048, maxGates = 128;
    static constexpr float surfaceFraction = .65F;
    static constexpr std::array<CellCoord, 4> horizontal{{{0, 0, 1}, {1, 0, 0},
                                                          {0, 0, -1}, {-1, 0, 0}}};

    struct Accent {
        Vec3 top, normal;
        float height, phase;
    };

    struct Section {
        std::vector<CellCoord> cells;
        std::vector<DrawVertex> vertices;
        std::vector<Accent> accents;
        std::vector<Vec3> impacts;
    };

  public:
    static constexpr std::size_t maxSplashes = 16;
    // Only real wetted landings own foam. The rings and spray are presentational
    // and rebuilt from a small fixed budget without touching the solver.
    static void append_splash(std::vector<DrawVertex> &out, Vec3 center, double seconds) {
        constexpr std::array rim{
            Vec3{1,0,0}, Vec3{.71F,0,-.71F}, Vec3{0,0,-1}, Vec3{-.71F,0,-.71F},
            Vec3{-1,0,0}, Vec3{-.71F,0,.71F}, Vec3{0,0,1}, Vec3{.71F,0,.71F}};
        const auto seed = static_cast<unsigned>(std::abs(center.x * 13.F + center.z * 29.F));
        const auto phase = [&](double rate, unsigned n) {
            const auto t = seconds * rate + static_cast<double>((seed + n * 37U) % 97U) / 97.;
            return static_cast<float>(t - std::floor(t));
        };
        const float age = phase(.91, 0);
        const float radius = .16F + .54F * age;
        const Color ring{.44F,.79F,.89F,.34F * (1.F - age)};
        for (std::size_t i = 0; i < rim.size(); ++i) {
            const auto a = rim[i], b = rim[(i + 1) % rim.size()];
            const std::array corners{a * radius, b * radius, b * (radius - .05F), a * (radius - .05F)};
            for (const auto index : kTriangleCorners)
                out.push_back({center + corners[index], kEmissiveWorldNormal, ring});
        }
        for (unsigned i = 0; i < 4; ++i) {
            const float t = phase(1.5 + .26 * i, i);
            const float scale = static_cast<float>(i);
            const auto p = center + rim[(seed + i * 3U) % rim.size()] * (.14F + t * .39F) +
                           Vec3{0, (1.2F + .33F * scale) * t * (1.F - t), 0};
            const float side = .042F + .018F * scale;
            for (const auto &face : kFaceCorners)
                for (const auto index : kTriangleCorners)
                    out.push_back({p + (face[index] - Vec3{.5F,0,.5F}) * side, kEmissiveWorldNormal,
                                   {.54F,.85F,1.F,.67F - .34F * t}});
        }
    }

  private:
    struct WetCell {
        unsigned remaining;
        CellCoord parent;
        unsigned distance;
    };

    struct FleckSegment {
        Vec3 from, to;
        float end;
    };

    [[nodiscard]] LiquidSpace space(CellCoord cell) const {
        return gates_.contains(cell) ? LiquidSpace::blocked : definition_.liquid_space(cell);
    }

    [[nodiscard]] bool falling_at(CellCoord cell) const {
        return space(offset(cell, {0, -1, 0})) != LiquidSpace::blocked;
    }

    [[nodiscard]] float fill_at(CellCoord cell) const {
        return water_.contains(offset(cell, {0, 1, 0})) ? 1.F : surfaceFraction;
    }

    void restart() {
        water_.clear();
        sections_.clear();
        frontier_.clear();
        queued_.clear();
        dirty_.clear();
        outlet_.reset();
        flowEnd_.reset();
        fleckPath_.clear();
        flowSoundCount_ = 0;
        if (source_ && space(source_->cell) == LiquidSpace::flowable) {
            spread(source_->cell, source_->cell, maxRun);
            rebuild(sectionOf(source_->cell));
            dirty_.clear();
        }
    }

    void visit(CellCoord from, CellCoord cell, LiquidSpace space, unsigned remaining) {
        if (space == LiquidSpace::receivingWater && !outlet_) {
            outlet_ = cell;
            flowEnd_ = from;
        } else if (space == LiquidSpace::flowable) {
            spread(from, cell, remaining);
        }
    }

    void spread(CellCoord from, CellCoord cell, unsigned remaining) {
        const auto existing = water_.find(cell);
        if (existing != water_.end()) {
            if (existing->second.remaining >= remaining)
                return;
            existing->second.remaining = remaining;
        } else {
            if (water_.size() == maxCells)
                return;
            const unsigned distance = from == cell ? 0U : water_.at(from).distance + 1U;
            water_.emplace(cell, WetCell{remaining, from, distance});
            if (!outlet_ && (!flowEnd_ || cell.y < flowEnd_->y ||
                             (cell.y == flowEnd_->y && distance > water_.at(*flowEnd_).distance)))
                flowEnd_ = cell;

            const auto section = sectionOf(cell);
            sections_[section].cells.push_back(cell);
            for (int y = -1; y <= 1; ++y) {
                // A new cell can cover a face at its height or close the gap in a drop above it.
                mark_dirty(offset(cell, {0, y, 0}));
                for (const auto direction : horizontal)
                    mark_dirty(offset(cell, {direction.x, y, direction.z}));
            }
        }
        if (queued_.insert(cell).second)
            frontier_.push_back(cell);
    }

    void mark_dirty(CellCoord cell) {
        const auto key = sectionOf(cell);
        if (sections_.contains(key))
            dirty_.insert(key);
    }

    void rebuild(SectionCoord key) {
        auto &section = sections_.at(key);
        section.vertices.clear();
        section.accents.clear();
        section.impacts.clear();
        ++remeshes_;
        for (const auto cell : section.cells) {
            const float top = fill_at(cell);
            const bool falling = falling_at(cell);
            const auto under = offset(cell, {0, -1, 0});
            const bool animated = definition_.water_motion();
            Vec3 current{};
            if (animated) {
                const bool receiver = space(under) == LiquidSpace::receivingWater;
                const bool landing = falling && water_.contains(under) && !falling_at(under);
                if ((receiver || landing) && section.impacts.size() < maxSplashes) {
                    const float y = static_cast<float>(cell.y) - (landing ? 1.F - surfaceFraction : 0.F);
                    const Vec3 point{static_cast<float>(cell.x) + .5F, y,
                                     static_cast<float>(cell.z) + .5F};
                    section.impacts.push_back(point * kWorldVoxelSize + Vec3{0, .016F, 0});
                }
                if (falling) {
                    current = {0, .95F, 0};
                } else {
                    current = sample(cell, 0.F).direction * .67F;
                    current.y = water_.contains(offset(cell, {0, 1, 0})) ? .84F : .33F;
                }
            }
            for (unsigned face = 0; face < kFaceDirections.size(); ++face) {
                if (face == 3)
                    continue;
                const auto neighbor = offset(cell, kFaceDirections[face]);
                // Propagation may reject an air cell outside the channel. Meshing uses
                // the actual terrain material to hide faces against banks and pond water.
                if (water_.contains(neighbor) ||
                    definition_.materials()[definition_.material(neighbor)].visible)
                    continue;

                const bool exposedDrop = face != 2 &&
                    water_.contains(offset(neighbor, {0, -1, 0}));
                const float bottom = exposedDrop ? surfaceFraction - 1.F : 0.F;
                if (!animated && face != 2 && falling && section.accents.size() < 64) {
                    // Legacy worlds receive sparse streaks. Animated sheets
                    // already move in the shader and need no extra overlay.
                    const auto seed = static_cast<std::uint64_t>(cell.x) * 73856093U ^
                                      static_cast<std::uint64_t>(cell.y) * 19349663U ^
                                      static_cast<std::uint64_t>(cell.z) * 83492791U ^ (face * 2654435761U);
                    if (seed % 5U == 0U) {
                        const auto normal = kFaceNormals[face];
                        const auto tangent = Vec3{normal.z, 0, -normal.x};
                        const auto lateral = static_cast<float>((seed >> 8U) % 101U) * .0016F - .08F;
                        const Vec3 center{static_cast<float>(cell.x) + .5F,
                                          static_cast<float>(cell.y) + top,
                                          static_cast<float>(cell.z) + .5F};
                        section.accents.push_back({center * kWorldVoxelSize +
                                                      normal * (kWorldVoxelSize * .5F + .002F) + tangent * lateral,
                                                  normal, (top - bottom) * kWorldVoxelSize,
                                                  static_cast<float>((seed >> 16U) % 257U) / 257.F});
                    }
                }
                const bool againstLedge = exposedDrop &&
                    definition_.materials()[definition_.material(under)].solid;
                const auto normal = animated && (face == 2 || falling || exposedDrop)
                    ? encode_liquid_face(kFaceNormals[face], current) : kFaceNormals[face];
                for (const auto index : kTriangleCorners) {
                    const auto p = kFaceCorners[face][index];
                    const Vec3 position{static_cast<float>(cell.x + static_cast<int>(p.x)),
                                        static_cast<float>(cell.y) + (p.y == 1.F ? top : bottom),
                                        static_cast<float>(cell.z + static_cast<int>(p.z))};
                    // Tuck the foot of a cascade just into the downstream water so it
                    // meets the lower surface without sharing a plane with the solid step.
                    const auto inset = againstLedge && p.y == 0.F ? .012F : 0.F;
                    section.vertices.push_back({position * kWorldVoxelSize + kFaceNormals[face] * inset,
                                                normal, source_->color});
                }
            }
        }
    }

    void rebuild_fleck_path() {
        fleckPath_.clear();
        flowSoundCount_ = 0;
        if (!flowEnd_)
            return;
        std::vector<CellCoord> path;
        for (auto cell = *flowEnd_;; cell = water_.at(cell).parent) {
            path.push_back(cell);
            if (cell == source_->cell)
                break;
        }

        const auto center = [](CellCoord cell, float height) {
            return Vec3{static_cast<float>(cell.x) + .5F, static_cast<float>(cell.y) + height,
                        static_cast<float>(cell.z) + .5F} * kWorldVoxelSize;
        };
        float time = 0.F;
        auto last = center(path.back(), surfaceFraction - .035F);
        Vec3 heading{0, 0, 1};
        const auto append = [&](Vec3 next, float speed) {
            time += std::sqrt(lengthSquared(next - last)) / speed;
            fleckPath_.push_back({last, next, time});
            last = next;
        };
        // First-arrival parents point upstream in the actual fill graph. They are
        // retained for the visuals only and never affect the frontier or the water level.
        for (auto it = path.rbegin() + 1; it != path.rend(); ++it) {
            const auto next = center(*it, surfaceFraction - .035F);
            const bool drop = it->y < (it - 1)->y;
            if (!drop)
                heading = normalized(next - last);
            if (collectFlowSounds_) {
                // One wash and at most one drop per 12 m horizontal region.
                // The anchor is a wet member of the same first-arrival flow path.
                const auto regionX = static_cast<std::uint64_t>(it->x / 36);
                const auto regionZ = static_cast<std::uint64_t>(it->z / 36);
                const auto region = (regionX << 24U) | regionZ;
                const auto addSound = [&](SoundCue cue, float gain) {
                    const auto key = 16U + region * 2U + (cue == SoundCue::drop ? 1U : 0U);
                    const auto populated = std::span{flowSounds_}.first(flowSoundCount_);
                    if (flowSoundCount_ < flowSounds_.size() &&
                        std::none_of(populated.begin(), populated.end(),
                                     [key](const auto &source) { return source.key == key; }))
                        flowSounds_[flowSoundCount_++] = {key, next, cue, gain};
                };
                addSound(SoundCue::creek, .7F);
                if (drop)
                    addSound(SoundCue::drop, .9F);
            }
            append(next, drop ? 1.9F : .84F);
        }
        if (outlet_) {
            append(center(*outlet_, .94F), 1.9F);
            append(last + heading * .10F, .15F);
        }
    }

    const WorldDefinition &definition_;
    const std::optional<LiquidSource> source_;
    std::map<CellCoord, WetCell> water_;
    std::optional<CellCoord> flowEnd_, outlet_;
    std::vector<FleckSegment> fleckPath_;
    std::array<SoundSource, 8> flowSounds_{};
    std::size_t flowSoundCount_{};
    bool collectFlowSounds_{};
    std::deque<CellCoord> frontier_;
    std::set<CellCoord> queued_, gates_;
    std::map<SectionCoord, Section> sections_;
    std::set<SectionCoord> dirty_;
    std::size_t visits_{}, remeshes_{};
};

} // namespace birch::detail
