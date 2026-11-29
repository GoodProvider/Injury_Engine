# Precision notes

[Precision](https://www.nexusmods.com/skyrimspecialedition/mods/72347) by ersh replaces vanilla melee hit
detection with physics. Each swing gets a collision capsule on the weapon or hand, and hits land where that capsule
touches the target's ragdoll, a copy of the skeleton that follows the animation. These notes cover what Injury_Engine
needs to know about it: why torture punches and whip lashes miss a crouched victim, and how Precision's API could tell
us **which body part a hit landed on**.

| | |
|---|---|
| Installed | `../Precision` (MO2), file `Precision 72347 2.0.6`: `SKSE/Plugins/Precision.dll` + `.pdb`, `Precision_base.toml`, Nemesis patch `colis`. No source in the mod folder. |
| Source | [github.com/ersh1/Precision](https://github.com/ersh1/Precision), branch `main`, last commit "Version 2.0.6" (2026-09-01), the same version as installed |
| License | GPL-3.0-or-later with a modding exception. [`src/PrecisionAPI.h`](https://github.com/ersh1/Precision/blob/main/src/PrecisionAPI.h) says: "Copy this file into your own project if you wish to use this API". |
| Read on | 2026-11-29 (source links below point at `main`; line numbers are from that day) |

## Notes

| File | Contents |
|---|---|
| [hit-pipeline.md](hit-pipeline.md) | How a Precision hit happens, from the animation event to `DealDamage`, and where our hooks sit in that path |
| [api.md](api.md) | The modder API (interface versions V1–V4): what each part is for us, how to request it, threading, and traps |
| [body-part-detection.md](body-part-detection.md) | A design for mapping a Precision hit to an Injury_Engine body part |
| [crouched-victim-misses.md](crouched-victim-misses.md) | Why torture swings miss a cowering or covering victim, and fixes ranked by value |

## Conclusions

1. Precision ends every melee hit in the vanilla function `DealDamage` (`RELOCATION_ID(37673, 38627)`). Our
   `ProcessHitData` hook sits inside that function, so torture classification keeps working under Precision.
2. During a swing that has a Precision collision, vanilla hit detection is **off**. If the capsule passes over a
   crouched ragdoll, the hit is lost; no vanilla fallback lands it.
3. Precision pitches an NPC's swing only toward a **combat target** (graph variable `Collision_PitchMult`). Torturers
   are out of combat, so they swing level. Our `SetLooking` call is not what Precision reads.
4. A `PreHitCallback` gets the exact rigid body that was hit, on the main thread, right before the same `DealDamage`
   call. That body's node name (`NPC Head [Head]`, `NPC L Forearm [LLar]`, ...) gives the body part.
5. Do **not** use `ToggleDisableActor` on a victim: it makes the victim impossible to hit at all.
