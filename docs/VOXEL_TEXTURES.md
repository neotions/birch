# Native streamed voxel textures

A game registers opaque 16×16 PNG tiles with `Renderer::set_voxel_texture_files`. Tile order is the layer ID: the first file is layer 1, up to layer 127. Layer 0 is the flat-color path. Set the visual binding with `MaterialRegistry::set_texture(materialId, layer)` before constructing the world. Missing, malformed, or nonopaque PNGs fall back to the existing material color. The three authored Hazardous Realm tiles are game content, not built into the engine.

A game may opt into sparse detail PNGs by passing the first one-based detail layer and a blend strength to `set_voxel_texture_files`. From that layer onward alpha controls pigment coverage. Earlier layers still require opaque tiles. Dangerous Cavern sets the detail strength to 0.29.

The native streamed terrain shader projects a tile once per cell on the dominant face axis. It keeps pixels crisp up close and uses prefiltered mip levels in the distance. Existing lighting and contact shade still apply. Layer metadata uses the spare byte of the 20-byte GPU terrain vertex, so textures do not add geometry or increase that stride. Collision, editing, material IDs, and wet surfaces are unaffected. The older direct World path, browser, and far terrain meshes still use their flat colors.

In Hazardous Realm, the packed trail uses dirt.png, buttress bark uses bark.png, and exposed stone uses stone.png. Each demo tile matches its material color with only 6–7 low-contrast accent pixels. Unbound surfaces, including terrace soil, keep their smooth base colors. Art is original and not sourced from a Minecraft asset.

