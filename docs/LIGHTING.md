# Native world lighting

A streamed world can override `WorldSceneProvider::atmosphere_lighting()`
to adjust the sampled atmosphere without changing the renderer or setting a
global exposure. A provider supplies scene data; `sample_atmosphere` applies it.

| Setting | Scales |
| --- | --- |
| `ambientGain` | The linear RGB environmental fill on world surfaces |
| `keyGain` | The linear RGB sun key, when the sun contributes |
| `skyGain` | The linear RGB horizon and zenith colors |

Each gain is in [0, 4], defaults to 1, and may be zero. Native WorldDefinition
rejects invalid authored profiles; direct sampling with an invalid value falls
back to the neutral profile. Gains do not alter the sampling clock, sun
direction, sky blend weights, local point/spotlight definitions, or HUD.
`fixed_solar_hour()` is a separate choice; a gain applies at every sampled hour.

Hazardous Realm authors a 22:00 solar hour and gains of .42, .62, and .59.
Other bundled worlds use the neutral profile. The flashlight is the existing
held item and retains the same spotlight; its beam gains contrast because the
forest outside it is darker.

## World glow

For a visible glow use [`draw_world_glow`](../engine/include/birch/world_glow.hpp).
It appends a bright voxel to the caller's opaque list and a feathered, tinted
halo to the translucent list for the same frame. Both use world depth and fog.
It works with bloom disabled. The default profile is the wand bolt, with a
0.15 m core and a 0.30 m halo radius. Set the core size to zero for a model
that already supplies its own solid geometry.

Games choose tint, size and intensity. Use `glow_radius` to bound the apparent
halo radius as a fraction of view height through distance and zoom. It returns
zero outside the depth range. Keep collision and light range independent of
this visual size. A gain from zero to one fades the effect in. Invalid geometry
or zero gain emits nothing.

For a weapon or other model projected into the foreground pass, call
`draw_projected_glow` after the model with its projected anchor and a radius
in drawable pixels. It shares the world halo's falloff and preserves the
model's screen depth. Draw optical overlays after it.

Use `kEmissiveWorldNormal` alone for a self-lit surface. A `PointLight` adds
spill to nearby surfaces and consumes a light slot. Neither alone produces a
halo against empty sky.

