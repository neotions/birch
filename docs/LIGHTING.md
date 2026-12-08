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

