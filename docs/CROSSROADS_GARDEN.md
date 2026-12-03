# Birch crossroads and garden playtest

## Starting point

Spawn at the crossroads in native Birch World. Keep the signpost and routes visible from spawn, with a small garden plot just off one road. Place the plot so a normal walk can carry the player far enough to unload it and return. The garden and streaming should be built together as one playable test.

## Coefficient table proof of concept

The garden is the MVP for coefficient-driven simulation. Start with one species and one shared coefficient row, for example a dry growth rate and a wet growth rate. Store each plant’s accumulated growth separately from that row. A watering event closes out the old time interval and changes the plot’s conditions for the next one. On return, evaluate all the plants in a CPU batch through the current simulation time, then map their growth values to visible stages. Use fixed-point growth units or another explicit numeric rule so splitting a time interval for an online update does not change the outcome.

The proof has two parts: the watered half grows faster, and an unloaded plot gives the same results as the continuously loaded control. No per-plant background ticks, GPU acceleration or full ecosystem needed.

## First walk

1. Spawn on collision-ready ground at the crossroads, follow a sign, and visit the garden.

2. Water half the plot. Walk far enough to evict its chunk and advance the world clock by a known interval.

3. Return. The plot should load with the same plants and watering history. Growth at the same simulation time should match a control run where the garden never unloaded.

4. Check that the route, sign interaction and walking surface still work after reloading. Log when the garden leaves and reenters memory so the test actually exercises eviction.

Use one plot and one species to start. The plant data and plot events persist independently of terrain meshes. Keep Babylon unchanged for this milestone. See the [native streaming design and simulation principles](NATIVE_WORLD_DESIGN.md).

Each half contains the same six varieties, laid out in matching order.
Stem height, crown width, color, and leaf pairs make the shared stage visible.
Leaf pairs appear at stages 2, 4 and 6. Aim at either half and press E, leave
the retention ring in full World, then return to compare the rows. Mini stays
resident and is useful for comparing the plant silhouettes up close.
