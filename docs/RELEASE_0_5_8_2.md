# Birch 0.5.8.2: local save slot

Dangerous Cavern 0.0.2 is the first consumer. Birch owns a bounded,
versioned snapshot slot with transactional replacement and explicit read status.
Cavern owns the character payload and the XP rules. Storage does not know
what XP or level 2 means; the HUD still reads the player entity.

A regular session reads the slot before creating its player and writes the
current experience on a normal exit. Combat never blocks on a disk write.
The first slot is written after a playable session, even if its XP is zero.
A stale session cannot overwrite another session's newer XP, and a failed
replacement leaves the previous record intact. Pack, preference, and character
files are distinct. The game restarts in town with a fresh world, clock, and
inventory. Only XP persists.

The next menu slice can check slot status for Continue and New Game without
asking the world simulation to start. That menu is not part of this update.

## Held-item HUD

Birch provides a read-only, styleable `HeldItemPanel` that draws game-selected
label/value rows and optional ranged bars inside a host-owned dock. Dangerous
Cavern opts in below its minimap. It reads the equipped entity and its live
attributes, so a lit torch changes its row immediately and an empty slot
shows nothing. Cavern chooses which rows and units matter; neither the
engine component nor the host owns damage, cast time, or light state.
Birch Demo does not opt in to the card.

## Verification scope

The save tests exercise independent opens, exact fractional XP, corrupt and
unsupported data, stale writers, and a transactional write failure. The native
Cavern regression earns XP with a real wand hit, saves it, and then restores it
in a freshly created session. Windows and publication are not implied by the
Dot's Linux verification.

On the Dot Linux build, all 12 targeted save and Cavern tests passed. A normal
SDL quit committed a fresh slot; a separate launch restored a test slot at
level 2, and the renderer preview did not modify that slot. A corrupt profile
failed with a diagnostic and remained byte-for-byte unchanged. The full native
Linux target used local GCC warning-demotions for pre-existing warnings; the
new storage source also passed a standalone strict GCC compile check.

The held-item checks cover card bounds, empty state, readable long values,
and Torch attributes changing through the actual item action. In a native
Dot playtest, selecting Wand showed 12 damage, 333 ms cast time and 30 m
range. Selecting Torch showed its live Unlit/Lit state, then selecting an
empty slot hid the card. No Windows playtest was performed for this patch.

## Cavern starter disciplines

The shared UI provides a bounded choice form that returns a stable ID on
acceptance. The engine has no classes: Cavern owns the options and stores
its chosen discipline separately from the existing XP snapshot. A canceled
picker does not open a world or save a selection. All six original pickups
are inside Birch Hearth, and packed revision 6 starts the player there.

Birch validates an actor's ability grant and cooldown on the simulation tick,
then dispatches a committed fact through the existing gameplay event queue.
The action bar can invoke a slot without changing held equipment. Magic uses
the generic one-hit absorb. Ranged and Melee prime their next standard weapon
action. Ranged burn reuses the periodic status scheduler and does not burn
on a miss or absorbed impact. Periodic damage is not yet credited toward XP.
No independent ability-cast scheduler or general form builder was added; the
first form is a single-choice component, and the first grants commit instantly.

### Status bars and Magic utility

The shared vitals HUD renders read-only timer snapshots below Health. Combat
ability timers read the same fixed-tick state as actual expiration,
consumption, and absorption. They are distinct from the action bar's cooldown.
Cavern uses the animation API for a violet Flux Ward pulse and the blade's
Power Strike glow. Slot 0 activates Magic's six-second Flux Sight. Its
world-space highlights reuse living encounter hitboxes and terrain
line-of-sight; they neither light the scene nor reveal enemies through walls.
