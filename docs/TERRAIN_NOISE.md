# Terrain noise experiments

Use Birch as a noise test bench. The goal is better terrain for Birch, not to prove that a new primitive beats simplex universally. An adaptation of simplex is a valid outcome. Compare replaceable samplers in the same native generation path with the same seeds, authored routes and camera. No production noise change is proposed in this patch.

## First study

The browser baseline was seeded cubic value noise, not the native terrain renderer. Birch Quintic Field (BQF) used seed-global rotations for four octaves of quintic value noise plus gain control. Across 12 fixed seeds the median fourfold gradient-direction bias proxy was 0.027 versus 0.085 for cubic value noise (about 68% lower); unrotated quintic was 0.093. Both improved Perlin and classic 2D simplex gave about 0.014 on this specific metric. This measures directional bias, not realism or a general preference ranking.

Two scalar Node/V8 runs gave about 103/107 ns per sample for BQF, 93/96 for browser cubic, 108/113 for local Perlin, and 128/148 for local simplex. These are implementation- and machine-specific scalar measurements, not native, GPU or frame-time results. Lean 4.8 checked six exact polynomial identities relevant to the quintic interpolant. That did not prove the floating-point implementation, visual quality or performance; separate JavaScript checks exercised seam overlap and ranges.

## Research direction

Keep cubic as the browser comparison and established gradient noise as a serious baseline. Compare fixed seeds, matching scale/amplitude, biome blends, slope distribution, road placement and real chunk-build/mesh times. Keep noise in absolute coordinates so chunks agree across load orders. Profile before introducing SIMD or GPU work. Add erosion or drainage only if it improves terrain that people walk through.

References: [Perlin's improved noise](https://mrl.cs.nyu.edu/~perlin/noise/), [Gustavson on simplex](https://cgvr.cs.uni-bremen.de/teaching/cg_literatur/simplexnoise.pdf), [Factorio noise expressions](https://factorio.com/blog/post/fff-390), [No Man's Sky continuous generation](https://www.gdcvault.com/play/1024265/), [analytical erosion](https://doi.org/10.1111/cgf.15033) and [multi-scale erosion](https://doi.org/10.1145/3658200). The illustrated study and reproduction materials are separate from the runtime.
