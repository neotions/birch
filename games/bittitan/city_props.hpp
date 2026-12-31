#pragma once
#include "map_facade.hpp"

namespace bittitan::map_geometry {
void tree(Block &b, float x, float z, float h, unsigned seed, float y = 0);
void transit_gallery(const Facade &f, float base, float height, bool sunrise);
void container(Block &b, float x, float y, float z, unsigned seed);
} // namespace bittitan::map_geometry
