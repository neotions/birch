// Included by render.cpp after Renderer::Impl. The simulation owns the edit
// and GPU budget; this layer only owns buffers and visibility on its thread.
namespace {
std::size_t terrain_payload_bytes(std::size_t vertices) noexcept {
    return vertices * sizeof(TerrainVertex);
}

template <class Backend, class Payload>
void allocate_column_payload(Backend &gpu, Payload &out, std::size_t vertexCount) {
    if (vertexCount % 3 != 0 ||
        vertexCount > std::numeric_limits<Uint32>::max() / sizeof(TerrainVertex))
        throw std::invalid_argument("invalid streamed terrain vertex count");
    const auto bytes = terrain_payload_bytes(vertexCount);
    if (bytes > std::numeric_limits<std::size_t>::max() - gpu.streamedBytes)
        throw std::length_error("streamed terrain byte counter overflow");
    if (bytes) {
        SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_VERTEX, static_cast<Uint32>(bytes), 0};
        out.buffer.reset(SDL_CreateGPUBuffer(gpu.gpu, &info));
        if (!out.buffer)
            throw TerrainCapacityError(std::string("BIRCH_GPU: streamed terrain buffer allocation: ") +
                                       SDL_GetError());
    }
    out.vertexCount = static_cast<Uint32>(vertexCount);
}

template <class Backend, class Payload>
void append_column_section(Backend &gpu, Payload &staged, std::span<const DrawVertex> vertices,
                           Vec3 center, float halfSize) {
    if (staged.published || vertices.empty() || vertices.size() % 3 != 0 ||
        vertices.size() > staged.vertexCount - staged.uploaded || !finite(center) ||
        !std::isfinite(halfSize) || halfSize <= 0.F)
        throw std::invalid_argument("invalid streamed terrain section");
    const auto count = static_cast<Uint32>(vertices.size());
    // Each section belongs to one pass. Its first vertex classifies the
    // entire range, so the mesh builder must split water from opaque faces.
    auto &ranges = vertices.front().color.a < 1.F ? staged.translucent : staged.ranges;
    ranges.push_back({staged.uploaded, count, center, halfSize});
    try {
        gpu.upload_terrain(staged.buffer.get(),
                           static_cast<Uint32>(terrain_payload_bytes(staged.uploaded)), vertices, true);
    } catch (...) {
        ranges.pop_back();
        throw;
    }
    staged.uploaded += count;
}
} // namespace

std::size_t Renderer::terrain_allocation_bytes(std::size_t vertexCount) noexcept {
    return terrain_payload_bytes(vertexCount);
}

void Renderer::begin_terrain_column(ColumnCoord key, std::size_t vertexCount) {
    auto & i = *impl_;
    if (const auto *layer = i.active_terrain_layer(); layer && layer->columns.contains(key))
        throw std::logic_error("streamed terrain column already exists");
    Impl::TerrainColumn column(i.gpu);
    allocate_column_payload(i, column, vertexCount);
    i.terrainLayers[i.selectedTerrainLayer].columns.emplace(key, std::move(column));
    i.streamedBytes += terrain_payload_bytes(vertexCount);
}

void Renderer::upload_terrain_section(ColumnCoord key, std::span<const DrawVertex> vertices,
                                      Vec3 center, float halfSize) {
    auto & i = *impl_;
    append_column_section(i, i.terrainLayers.at(i.selectedTerrainLayer).columns.at(key), vertices, center, halfSize);
}

void Renderer::publish_terrain_column(ColumnCoord key) {
    auto & i = *impl_;
    auto &layer = i.terrainLayers.at(i.selectedTerrainLayer);
    auto &column = layer.columns.at(key);
    if (column.published || column.uploaded != column.vertexCount)
        throw std::logic_error("streamed terrain column has invalid publication state");
    // uploaded counts vertices submitted to the queue. Later draws see
    // those copies in order, so publication needs no CPU wait for completion.
    column.published = true;
    layer.publishedVertices += column.vertexCount;
}

void Renderer::begin_terrain_replacement(ColumnCoord key, std::size_t vertexCount) {
    auto & i = *impl_;
    auto &layer = i.terrainLayers.at(i.selectedTerrainLayer);
    const auto it = layer.columns.find(key);
    if (it == layer.columns.end() || !it->second.published || it->second.replacement)
        throw std::logic_error("replacement needs a published column with no staged edit");
    // Never insert this payload into the draw traversal. The old ranges and
    // buffer stay live while the owner's upload budget spans multiple frames.
    auto candidate = std::make_unique<Impl::TerrainPayload>(i.gpu);
    allocate_column_payload(i, *candidate, vertexCount);
    it->second.replacement = std::move(candidate);
    i.streamedBytes += terrain_payload_bytes(vertexCount);
}

void Renderer::upload_terrain_replacement_section(ColumnCoord key, std::span<const DrawVertex> vertices,
                                                  Vec3 center, float halfSize) {
    auto & i = *impl_;
    auto & candidate = i.terrainLayers.at(i.selectedTerrainLayer).columns.at(key).replacement;
    if (!candidate)
        throw std::logic_error("terrain replacement was not staged");
    append_column_section(i, *candidate, vertices, center, halfSize);
}

void Renderer::publish_terrain_replacement(ColumnCoord key) noexcept {
    auto & i = *impl_;
    auto *layer = i.active_terrain_layer();
    if (!layer)
        return;
    const auto it = layer->columns.find(key);
    if (it == layer->columns.end())
        return;
    auto & column = it->second;
    if (!column.replacement || column.replacement->uploaded != column.replacement->vertexCount)
        return;
    // The owner checks all affected columns before publishing any of them.
    // No draw or simulation step interleaves those swaps. SDL defers freeing
    // old buffers used by earlier command buffers; no device-wide fence.
    const auto oldCount = column.vertexCount;
    column.replacement->published = true;
    static_assert(std::is_nothrow_move_assignable_v<Impl::TerrainPayload>);
    static_cast<Impl::TerrainPayload &>(column) = std::move(*column.replacement);
    column.replacement.reset();
    layer->publishedVertices = layer->publishedVertices - oldCount + column.vertexCount;
    i.streamedBytes -= terrain_payload_bytes(oldCount);
}

void Renderer::cancel_terrain_replacement(ColumnCoord key) noexcept {
    auto & i = *impl_;
    auto *layer = i.active_terrain_layer();
    if (!layer)
        return;
    const auto it = layer->columns.find(key);
    if (it == layer->columns.end() || !it->second.replacement)
        return;
    i.streamedBytes -= terrain_payload_bytes(it->second.replacement->vertexCount);
    it->second.replacement.reset();
}

void Renderer::remove_terrain_column(ColumnCoord key) noexcept {
    auto & i = *impl_;
    auto *layer = i.active_terrain_layer();
    if (!layer)
        return;
    const auto it = layer->columns.find(key);
    if (it == layer->columns.end())
        return;
    auto & column = it->second;
    if (column.replacement)
        i.streamedBytes -= terrain_payload_bytes(column.replacement->vertexCount);
    i.streamedBytes -= terrain_payload_bytes(column.vertexCount);
    if (column.published)
        layer->publishedVertices -= column.vertexCount;
    layer->columns.erase(it);
    i.prune_terrain_layer();
}
