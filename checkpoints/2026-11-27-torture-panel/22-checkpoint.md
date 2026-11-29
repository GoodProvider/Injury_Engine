# Torture panel checkpoint 22 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–21 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoint 21 (the `AddImpact` crash fix). **Verified:** no crash. Arrows into walls and the floor make no
impact lines and no narration. APC maps the head bone to face / lips for arrows and spells. Two bugs found and fixed.

## Logs

[logs/2026-11-29-12-20-25/](logs/2026-11-29-12-20-25/) (`MANIFEST.txt`): `Injury_Engine.log`, `Papyrus.0.log`. No new
crash log. No loose files to move.

## Findings

| Test | Result | Evidence |
|---|---|---|
| Arrow into Nia's head, narrated as left arm | **bug, fixed** | [Injury_Engine.log:310](logs/2026-11-29-12-20-25/Injury_Engine.log#L310) impact -> face. [:315](logs/2026-11-29-12-20-25/Injury_Engine.log#L315) `physical:true`, then [:317](logs/2026-11-29-12-20-25/Injury_Engine.log#L317) left arm. Arrows arrive as weapon hits (the bow's `HitData`), and that path read only Precision's melee stash. Leg arrow: impact left leg [:357](logs/2026-11-29-12-20-25/Injury_Engine.log#L357), hit on right arm [:363](logs/2026-11-29-12-20-25/Injury_Engine.log#L363). |
| Arrow into Nia's leg, no direct narration | by design | [Papyrus.0.log:1185-1186](logs/2026-11-29-12-20-25/Papyrus.0.log#L1185): reply gate `Closed`. Nia had not answered the first arrow's narration and the 15 s timeout had not run out (12.5 s). Sent as a short-lived event. |
| "Fireball" into Nia / Coralyn, no narration | by design | The spell was `00012FCD` = vanilla **Flames** ([:423](logs/2026-11-29-12-20-25/Injury_Engine.log#L423)): 0.07-health ticks, about 1 real point, below the minor stage. Its impact mapped face / lips correctly. |
| Fire / whip / punch torture: the direct line names no part | **bug, fixed** | Events have parts ([:1382](logs/2026-11-29-12-20-25/Injury_Engine.log#L1382)), the direct start line doesn't ([:1439](logs/2026-11-29-12-20-25/Injury_Engine.log#L1439), [:2605](logs/2026-11-29-12-20-25/Injury_Engine.log#L2605), [:2831](logs/2026-11-29-12-20-25/Injury_Engine.log#L2831), [:2943](logs/2026-11-29-12-20-25/Injury_Engine.log#L2943)): `AttackLine(..., sceneStart)` dropped the part tail and wrote ", The heat ...". |

Torture fire parts come from `part_weights`, not from the impact (by design: the chain aims at Spine2). The head only
shows when a point lands on the face.

## Results

| Part | Change |
|---|---|
| [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) | `HandleHealthDamage`: weapon hits take `TakePart`, else `TakeProjectilePart(..., consume = true)`. |
| [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) / `.h` | `TakeProjectilePart` gets `consume` (erases the stash). Spell ticks still keep it. |
| [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) `AttackLine` | Scene start: `sentence + " hitting {target}'s {parts}" + ". " + level text after its first sentence` (or the whole level text when it has no sentence break). |
| DLL | `make dll` built and deployed: `SKSE/Plugins/Injury_Engine.dll` 12:21. |
| Docs | CLAUDE.md (projectile paragraph, scene line), KNOWLEDGEBASE (APC: arrows are weapon hits), APC note, CHANGELOG (Body parts, new Narration section). |

## Not yet tested (risks)

1. Arrow part after the fix (head -> face, leg -> leg).
2. The new start-line wording for every torture type (whipping, punching, fire, frost, shock, slapping).
3. A damaging projectile spell (Firebolt / Fireball / Ice Spike) that passes the minor stage: is the narrated part the impact's part?
4. Still open from 18/20/21: Lightning Bolt (bone or capsule?), the missed punch / slap landing, a start without
   Precision, creature `nodes`.

## Next

1. Profile SkyrimNet SexLab, verbose logging on.
2. Bow: shoot an NPC in the head, then in a leg. Expect `projectile impact ... -> part face`, then `health: ... | arrow face`, and the narration names the face (then the same for the leg).
3. Start a fire, whip and punch torture. The first `Torture:direct:Start` line should name the part, with no ", The".
4. Firebolt or Ice Spike into an NPC until it is wounded. The narrated part should be the impact part. Also Lightning Bolt (node or `capsule`?).
5. Bring `Injury_Engine.log` + `Papyrus.0.log` (+ any crash log). Resume from `23-checkpoint.md`.
