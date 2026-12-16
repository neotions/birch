#pragma once

#include "birch/column_runtime.hpp"
#include "birch/distant_terrain.hpp"
#include "birch/render.hpp"

namespace birch::app {
// Native renderer sink shared by local play and replicated world views.
class TerrainVisuals final : public ColumnVisuals, public DistantTerrainSink {
    Renderer &renderer_;
  public:
    TerrainVisuals(Renderer &renderer, DistantLod lod, std::span<const DistantStructure> structures = {})
        : renderer_(renderer), distant(*this, lod, structures) {}
    std::size_t terrain_allocation_bytes(std::size_t vertices) const noexcept override {
        return Renderer::terrain_allocation_bytes(vertices);
    }
    void begin_terrain_column(ColumnCoord column, std::size_t vertices) override {
        renderer_.begin_terrain_column(column, vertices);
    }
    void upload_terrain_section(ColumnCoord column, std::span<const DrawVertex> vertices, Vec3 center, float halfSize) override {
        renderer_.upload_terrain_section(column, vertices, center, halfSize);
    }
    void publish_terrain_column(ColumnCoord column) override {
        renderer_.publish_terrain_column(column);
        distant.detail_published(column);
    }
    void remove_terrain_column(ColumnCoord column) noexcept override {
        renderer_.remove_terrain_column(column);
        distant.detail_removed(column);
    }
    bool supports_terrain_replacement() const noexcept override { return true; }
    void begin_terrain_replacement(ColumnCoord column, std::size_t count) override {
        renderer_.begin_terrain_replacement(column, count);
    }
    void upload_terrain_replacement_section(ColumnCoord column, std::span<const DrawVertex> vertices, Vec3 center, float halfSize) override {
        renderer_.upload_terrain_replacement_section(column, vertices, center, halfSize);
    }
    void publish_terrain_replacement(ColumnCoord column) noexcept override { renderer_.publish_terrain_replacement(column); }
    void cancel_terrain_replacement(ColumnCoord column) noexcept override { renderer_.cancel_terrain_replacement(column); }
    void upload_distant(ColumnCoord first, std::span<const DrawVertex> vertices, Aabb bounds) override {
        renderer_.upload_distant_patch(first, vertices, bounds);
    }
    void draw_distant_ranges(ColumnCoord first, std::span<const DistantDrawRange> ranges) override {
        renderer_.set_distant_ranges(first, ranges);
    }
    void remove_distant(ColumnCoord first) noexcept override { renderer_.remove_distant_patch(first); }
    DistantTerrain distant;
};
} // namespace birch::app
