# Assault

**Assault is a team attack-and-defend mode played across a sequence of objectives.**
The attackers push the front forward. The defenders try to stop them before
they finish the last objective. The environment can favor either team at a
given fight, but **every exclusive advantage must have a counterpart for the
other team at a different objective**.

Assault is the lead multiplayer mode for Bit Titans. Domination remains
available. [Olympus Assault](README.md#olympus-assault) is the first example.

## Define a match

**(N players + M bots) vs (N players + M bots) across O objectives**

| Variable | What the map designer specifies |
| --- | --- |
| N | Human player slots per side |
| M | Additional bots per side, with a breakdown by role |
| O | Ordered objectives, including the final win condition |

The two teams have the same starting allocation. A bot covering an empty
player slot still occupies one of the N slots. Count it only once. For example,
with six slots, four humans and two substitute pilots make a full pilot team.
The team still gets its M supporting bots.

For each objective, describe what the attackers must do, how defenders can
stop them, what advances the front and what each side gets from the environment.
One objective can require several actions. Taking both freight lift landings
on Olympus advances the front once.

## One capture bar per stage

**Design for future playtests.** Each capture stage has one shared bar from
0% to 100%. Attackers can fill it by holding the main point for the entire
capture. They can also split up and complete optional objectives elsewhere
in the stage to finish faster. Both routes advance the same bar.

Place side objectives far enough from the point that a pilot has to leave
the fight to reach them. Give defenders a route to intervene. For example,
at Pipe Crossing a squad could hold the trench while a pilot slips into a
side gallery to plant a bomb. Mars has to decide whether to send someone
to defuse it or keep everyone in the trench.

### Bomb objective

1. **Plant.** An attacker arms the bomb at the side site. The fuse starts.
   Planting alone gives no capture progress. The main point stays live.
2. **Defuse.** Defenders can defuse the bomb before it goes off. A defuse
   prevents the bonus and leaves progress earned on the point untouched.
   Attackers can try again.
3. **Detonate.** A successful blast adds **25 percentage points** to the
   current bar, even if the main point is contested. That site pays out once.
4. **Protect the gain.** The bomb's 25 points stay locked for the rest of
   the stage. Defenders can still roll back progress earned by holding the
   point. Show the locked portion at the start of the same bar so both teams
   can see how far it can fall.

| Play | Shared bar | Locked portion |
| --- | ---: | ---: |
| Attackers hold the point to 40% | 40% | 0% |
| A teammate plants in the gallery | 40% | 0% |
| The bomb detonates | 65% | 25% |
| Defenders take the point and roll back all reversible progress | 25% | 25% |

At 100% the front advances once. A blast at 80% finishes the stage. Excess
progress and any unresolved bombs expire when the stage ends. If attackers
reach 100% by holding the point while the fuse is running, they advance
immediately.

For the first playtest, try one 25-point bomb site and compare it with a
hold-only run. Check that both routes work, defenders have time to respond
and splitting the squad is worth the risk. Fuse length, interaction times,
overtime and the combined reward for multiple sites remain open for tuning.

## Environmental balance

Count support the map gives a team for that fight, such as a gunship covering
an approach or a battery guarding a hall. Count the advantage as a whole.
Two guns defending the same core can form one defensive advantage. Exclude
advantages earned during play, such as a Titan call-in or air superiority.

**Each objective has one unit of environmental balance.** The two shares
always add up to 1. Use the following values to review a route.

| Support at the objective | Attackers | Defenders | What must happen elsewhere |
| --- | --- | --- | --- |
| Neither side gets support | ½ | ½ | Nothing |
| Both sides have equivalent support at the same time | ½ | ½ | Nothing |
| Attackers alone have support | 1 | 0 | Give defenders exclusive support at another objective |
| Defenders alone have support | 0 | 1 | Give attackers exclusive support at another objective |

Pair exclusive objectives **one for one**. A fight where both teams get
support cancels out locally. It cannot repay an advantage from an earlier
fight. Across the complete route each team must receive O/2 units, including
when O is odd. Divide by O to get the map-wide shares of **½ + ½ = 1**.

For example, an opening escort for attackers, a gunship fighting a battery
in the middle, and guns for defenders alone at the finish give each side
1½ units over three objectives. Remove the final guns and the opening escort
is unpaired. Adding support for both sides to another fight leaves it unpaired.

Review what the map offers before players intervene. Shooting down the
gunship is a success for the defenders. It does not create a new obligation
to spawn a replacement. During playtests, check whether both sides can
actually use their support. A gun with no sight line into the fight cannot
balance a ship that covers the entire approach.

## Olympus today

Olympus has **N = 6** pilot slots and **M = 46** supporting bots per side
(30 grunts, 12 Hornets, one Harpoon and three Locusts). Earth takes 15 successive capture
objectives, then destroys the exposed core at Flight Dispatch. That makes
**O = 16** when counting demolition separately. Mars wins by running
out the clock and clearing the active objective of attackers.

| Fight | What the map provides | Balance review |
| --- | --- | --- |
| Wind Scoop | Earth gets an escort gunship. Mars has Central and East turrets in the foothills. | Check whether those turrets cover the opening fight before crediting Earth with an exclusive advantage. |
| Freight door | Earth's gunship and the Mars cliff batteries fire at each other. | A candidate for parity. Check their effective coverage and timing. |
| Flight Dispatch | Two Mars guns guard the exposed core. | Defender-only support. Pair it with an attacker-only objective. |

These are examples from the [layout](assault_layout.inc) and
[combat rules](assault.inc). The balance rule is a design requirement.
The current game does not enforce it. Before signing off on Olympus, review
every objective, including the siding, span, gantry and entry turrets.
Record each exclusive objective's counterpart and playtest both sides.
