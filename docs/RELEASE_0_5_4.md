# Birch 0.5.4 Alpha

## Mountain Vista

The same 4096 × 1024 × 4096-voxel world and high observation-deck spawn now open onto a mountain meadow. A timber cabin, a roughly 97 m gravel-and-grass runway, and the ravine platforms share the existing alpine palette. The updated ridges use more distinct silhouettes without replacing the valley trail or spruce forests.

At the meadow-side boarding grip, face the grip and press F. The trolley crosses about 84 m and automatically sets you down on the far platform. You can look around during the ride. Follow the trail from the landing. The runway is scenery for future flying work; no aircraft are included.

## Engine seam

The generic mount API attaches a player to a separate carrier entity, checks the swept player capsule and terrain readiness before each move, and accepts dismounts only at supported, clear foot positions. The game owns the cable path, speeds, boarding trigger and trolley art. The first API slice is player riding and translation only, not vehicle steering or aircraft physics.
