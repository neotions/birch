# Birch 0.4.5.1 Alpha: Shovel and item attributes

In The Laboratory, open **M** and find **Lush Cave**, west of the central hall, beside Terrain seam. A sign and shovel sit outside the cave. Press **F** to pick up the shovel, then **2** to equip it.

- Aim at the brown dirt block hanging from the entrance and **left-click**. It's an actual voxel blocking standing headroom. Once the lift commits, you can walk through without jumping.
- **Right-click** a solid face to place that same block. The starting durability is **20**; lifting the entrance block spends one use. Placement spends nothing, even with the shovel at 0/20.
- The shovel carries one block. Switching slots, blocked placement, or walking away while a move is preparing does not drop it. Slot **1**, the Bag, and ordinary **F** interaction still work as before.

## Engine and gameplay responsibilities

Birch stores bounded numeric attributes per item instance, separate from character attributes. Lua supplies the shovel's durability, reach, and allowed soil materials. C++ owns the fixed-tick edit, verifies the source and destination against the current world, and publishes matching terrain and collisions before changing durability or the carried material. A receipt for one edit cannot commit another. An old, unrelated, rejected, expired or unowned request cannot charge the item. The original movable Lab partition keeps its whole travel path clear of placed blocks.

The world owns the dirt cells, the cave terrain, and the sign. The shovel uses the same terrain API in any world. There is no inventory expansion, equipment drop/swap, world save, or cross-mount material migration in this patch.

