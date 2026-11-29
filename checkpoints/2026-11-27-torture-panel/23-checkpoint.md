# Torture panel checkpoint 23 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–22 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoint 22 (arrow part fix, scene start-line wording). User report:

| Test | User verdict |
|---|---|
| Arrow into the head | correct: face |
| Arrow into a leg | correct: leg |
| Torture frost near the leg | unknown: narrated ass (hole) |
| Torture frost near the head | error: narrated left arm |
| Whip to the head | correct: face |
| Torture frost near the head | error: narrated "left left" |

**Verified:** arrow parts (head -> face, thigh -> right leg), whip part, and the new start-line wording (part named,
no ", The").

## Logs

[logs/2026-11-29-12-44-58/](logs/2026-11-29-12-44-58/) (`MANIFEST.txt`): `Injury_Engine.log`, `Papyrus.0.log`. No
crash log from this session (newest is 11:58). No loose files to move.

## Findings

| Test | Result | Evidence |
|---|---|---|
| Arrow head / leg | **fixed (verified)** | Impact face [Injury_Engine.log:311](logs/2026-11-29-12-44-58/Injury_Engine.log#L311) -> narration face [Papyrus.0.log:1149](logs/2026-11-29-12-44-58/Papyrus.0.log#L1149). Impact right leg [:361](logs/2026-11-29-12-44-58/Injury_Engine.log#L361) -> [Papyrus.0.log:1175](logs/2026-11-29-12-44-58/Papyrus.0.log#L1175). |
| Start-line wording | **fixed (verified)** | [Papyrus.0.log:1217](logs/2026-11-29-12-44-58/Papyrus.0.log#L1217), [:1271](logs/2026-11-29-12-44-58/Papyrus.0.log#L1271), [:3466](logs/2026-11-29-12-44-58/Papyrus.0.log#L3466): "... hitting Coralyn's <part>. <level text>". |
| Frost near the head -> ass hole / left arm | **bug, fixed** | These were the player's own casts of Torture Frostbite (spell `FE05C817`, projectile `00018123`, [Injury_Engine.log:414](logs/2026-11-29-12-44-58/Injury_Engine.log#L414)), not a torture action. Points rolled by `part_weights`: ass hole [:421](logs/2026-11-29-12-44-58/Injury_Engine.log#L421), left arm [:451](logs/2026-11-29-12-44-58/Injury_Engine.log#L451), back, right leg. No `projectile impact` line: `NoteImpact` skipped every torture spell. |
| "left left" | no such text | The only third-cast line is the 12:43 cast, which was **Fire** narrated "left leg" ([Papyrus.0.log:3466](logs/2026-11-29-12-44-58/Papyrus.0.log#L3466)). Probably a typo for "left leg"; same cause as above. |

## Results

| Part | Change |
|---|---|
| [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) `NoteImpact` | A torture spell's impact is skipped only when the shooter runs a strike chain (`StrikeChain::IsStriking`). Free casts are stashed. |
| [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) `ModifyEffectActorValue` | Torture ticks pass `TakeProjectilePart(victim, caster, 1 s)` (not used up) to `OnDamage` as `preferredPart`. |
| [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) `OnTortureDamage` | The preferred part aims every point of a spell tick batch, not only the first (a full part spills via `NearestOpen`). Strike-chain casts and the direct-land path pass -1, unchanged. |
| DLL | `make dll` built and deployed: `SKSE/Plugins/Injury_Engine.dll` 12:46. |
| Docs | CLAUDE.md (projectile paragraph), CHANGELOG (Body parts), KNOWLEDGEBASE (APC torture spells), APC body-part-detection note. |

## Not yet tested (risks)

1. Free Torture Frostbite / Flames / Sparks cast at the head / leg: narrated part = impact part.
2. A torture **action** with fire / frost / shock still rolls `part_weights` (no `projectile impact` line for the torturer).
3. Sparks is a beam: does its impact hit the bone clone or the capsule under APC?
4. A sexual part never gets an impact (bone nodes map to core parts), so a free cast now never lands on nipples /
   pussy etc. unless spilling. Intended?
5. Still open: damaging projectile spell past the minor stage (Firebolt / Ice Spike), Lightning Bolt, missed punch /
   slap landing, a start without Precision, creature `nodes`.

## Next

1. Profile SkyrimNet SexLab, verbose logging on.
2. Cast Torture Frostbite at an NPC's head, then a leg (as the player). Expect `projectile impact ... (spell FE05C817 ...) -> part face`, then `torture: ... | frost face`, and the narration names the face (then the leg).
3. Same with Torture Flames and Torture Sparks (beam: node or `capsule`?).
4. Start a frost torture action on an NPC: parts should still vary (no impact lines from the torturer).
5. Firebolt or Ice Spike until wounded: narrated part = impact part.
6. Bring `Injury_Engine.log` + `Papyrus.0.log` (+ any crash log). Resume from `24-checkpoint.md`.
