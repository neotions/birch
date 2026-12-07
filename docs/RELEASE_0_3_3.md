# Birch 0.3.3-alpha

Escape opens **Day/night cycle**. Press **7** in the pause panel or choose the row to toggle it. It starts off, with the fixed lighting and the new clouds visible. The clock reads **Year 1, Day 1, 08:00** when you spawn. One real minute of active play advances one game hour. Midnight advances the day, day 365 rolls into the next year, and pause stops the clock. A fresh realm starts a new calendar.

## Mountain Vista

Mountain Vista now starts on an open timber observation deck partway up a mountain shoulder. Turn in place to see ridges beyond the valley in all directions. Walk through the gap on the downhill side and follow the switchbacks to the valley trailhead. The trail drops about 68 m and joins the existing Granite Saddle and Summit Cairn paths.

## Weather layer

World modes share deterministic cumulus, stratus, and cirrus placements. Cumulus and stratus use 32 m cells. Cirrus uses a finer 16 m grid aligned to the same origin. Each type uses a distinct height band above the playable terrain. The weather layer samples 640 m tiles and caches its exposed face templates, merging coplanar faces before rendering. Each view sorts the visible translucent faces before drawing the land and water. The layer fades with distance and has an 8,192 m cap. Cloud positions stay fixed in this preview.

`WeatherState` supplies the seed and coverage by cloud type. `sample_cloud` provides each tile's geometry choice and placement independently of terrain streaming. The calendar has a 365-day year. Seasons, precipitation, and persistence are outside this preview.

## Sunlight

Solar elevation controls the key light independently of hemispheric ambient light and directional haze. The low sun adds amber toward the horizon and leaves the upper sky and opposite horizon cooler. Twilight adds a muted mauve band after the sun sets. Color ramps use linear light with a gamma-2 display approximation. The water surface samples the same sky colors as the horizon. This preview has a fixed sun track and terrain occlusion, with no terrain-cast cloud shadows.

The art direction draws on research in [real-time atmospheric rendering](https://doi.org/10.1111/cgf.14050) and [precomputed atmospheric scattering](https://ebruneton.github.io/precomputed_atmospheric_scattering/index.html), and uses NOAA's explanations of [sky color](https://www.weather.gov/fgz/SkyBlue) and [cloud color](https://www.noaa.gov/jetstream/clouds/color-of-clouds).
