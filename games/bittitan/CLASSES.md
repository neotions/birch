# Pilot and Titan loadouts

## Pilot and Titan equipment

A seat owns its score, meter, current Pilot kit and next Pilot kit. The Pilot and the occupied vehicle have separate bodies and equipment. Entering a Titan preserves the Pilot's inventory. Stepping out leaves the Titan parked for its owner. Ejecting abandons the vehicle. The identity used for Discord and room admission is separate from both classes.

| Class | Choice | What stays fixed |
| --- | --- | --- |
| Pilot | Primary from AR, SMG, Sniper, LMG, Rail DMR, Heavy AR, Light AR, XM64 Compact, Model 2097 or F-303B | The primary is in slot 1, the sidearm in slot 2 and the anti-Titan weapon in slot 3. |
| Pilot | Pistol or M6 Magnum | Older classes keep the Pistol until you change the sidearm. |
| Pilot | Anti-Titan weapon from Rocket Launcher, Charge Rifle, Sparrow or Side Winder | The grapple, jump kit and impact grenade are standard equipment. |
| Titan | Vector, Lynx, Orion, Quasar, Viper, Sledge or Ares | The chassis supplies its weapon, abilities, Core and defensive rules as one kit. |
| Aircraft | Dart or Goliath through the deployment menu | Flight controls and countermeasures stay specific to the aircraft. Bots cannot claim the shared Goliath. |

The host validates all three weapon slots. A Pilot on foot may change weapons immediately within five metres of spawn before firing or throwing a grenade and before 900 playable ticks have elapsed. Editing never renews that window. The next spawn uses the last confirmed kit. A Titan deployment in Domination costs 20 meter points. A rejected deployment keeps those points.

## Proposals for a later playtest

None of these choices are selectable in this build. Start by comparing each option to the current kit in matched rounds on both maps. Change one slot at a time. Swap teams and repeat each route with the same spawn, primary weapon and player.

| Class and slot | Candidate and cost | Incompatible combinations | Balance check |
| --- | --- | --- | --- |
| Pilot movement perk | **Quick recovery** shortens the delay before jet fuel starts recovering. It replaces the second grapple charge. | Exclude any extra grapple or fuel capacity bonus. | Time the first trip to Downtown C and the summit approach on Cinder Basin. Record whether the Pilot can also escape without touching ground. |
| Pilot equipment | **Smoke canister** replaces the anti-Titan weapon with one short visual screen per life. | Exclude upgrades that reveal opponents through smoke. Keep enemy and friendly visibility symmetric. | Compare time alive inside a contested ring, objectives neutralized and damage to walkers. Check dense interiors and the open runway separately. |
| Titan defensive perk | **Reinforced shields** adds shield capacity at the cost of a longer recovery delay. It replaces the standard shield profile. | Exclude shield conversion, overshield stacking and any faster shield recovery modifier in the first trial. | Measure survival against a fixed anti-Titan volley, then time to full recovery. Check repeated short engagements and a dismount followed by reboarding. |
| Titan equipment | **Interceptor** replaces the chassis defensive ability. It stops one incoming rocket and then cools down. | Exclude simultaneous use with a barrier or projectile capture. Restrict the trial to walkers. | Compare damage taken from rockets and the Charge Rifle over two attacks. Verify that a second rocket during cooldown still lands and that parking never resets cooldown. |

Retain an option only if its cost matters in play. If a change improves approach time, escape and objective survival together, increase its cost or remove it. Before exposing a choice, add host validation, replication, persistence across boarding and respawn, and regression checks for its exclusions.
