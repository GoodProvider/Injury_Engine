# Torture panel checkpoint 20 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–19 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoints 18/19: verified Nia shown as torturer with stop selected by default. Also verified: whip to
collapse, a long torture, real melee on a tortured NPC (torture replaced first), a head hit. New panel request:
Coralyn, who was being tortured, was offered as torturer and the start was refused. User decision: list such actors
**greyed out** with a reason, like unusable methods. Then the next step from checkpoint 18: **projectile body parts**.

## Logs

[logs/2026-11-29-11-48-56/](logs/2026-11-29-11-48-56/) (`MANIFEST.txt`): `Injury_Engine.log` and `Papyrus.0.log`
of the 11:32–11:40 session. No loose files to move.

## Findings

- [Injury_Engine.log](logs/2026-11-29-11-48-56/Injury_Engine.log): `precision: API V4 found, pre-hit callback
  registered`; 87 `pitch -> ` lines; 42 `spill ...` lines that follow the graph (`left arm full -> back (dist 1)`,
  `back full -> left leg (dist 1, same side)`); 101 `precision hit ... -> part ...` lines (`NPC Head [Head]` → face,
  `NPC L UpperArm` → left arm). No errors, no new crash log. Checkpoint 18 (a), the graph and (c) work.
- No `landing` line. All 9 `2 swings missed at NN, stepping in to 40` lines are from the whip phase (11:36+), and
  landing only covers punch / slap. (b) is still untested, not failing.
- [Papyrus.0.log:1483](logs/2026-11-29-11-48-56/Papyrus.0.log#L1483) `...|Torturer|...` (handled by checkpoint 19's
  lowercasing). [1495–1497](logs/2026-11-29-11-48-56/Papyrus.0.log#L1495): the menu opened on Coralyn (`tortured`),
  then `BeginTorture: busy: Coralyn / Nia The Nerd`: she was picked as torturer while being tortured.

## Results

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `TortureStatus` gains a 6th field from the new `BusyList(t)`: `<fid>:torturing,<fid>:tortured,...` for every active slot. Compiled → `Scripts/Injury_Engine_Actions.pex`. |
| [injury_engine_torture.js](../../PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js) | `parseBusy` / `noteBusy` / `busyReason`. `actorCascade(..., role)` greys out busy leaves: torturer list "(being tortured)", tortured list "(torturing)". A torturing torturer stays selectable (switch / stop). Default picks (`choosePlainPair`, `render` fallbacks) skip busy actors; `canStart` refuses them. |
| [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) / [.h](../../SKSE_Source/include/PrecisionBridge.h) | `Projectile::AddImpact` (vfunc 0xBD) hooks on the arrow / missile / flame / cone / beam vtables, installed only when the Precision V4 API is found (never on VR). `NoteImpact`: a living actor victim, an actor shooter, not a torture spell → node (`GetOriginalFromClone`) → `PartForNode` (front / back from `-velocity`) → own stash `g_projStash`. Verbose `projectile impact ... -> part ...` or `capsule / no part` (once a second per pair). `TakeProjectilePart(victim, attacker, maxAge)`: kept, not used up. |
| [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) | `HandleHealthDamage`: melee → `TakePart` (0.1 s); a real non-melee, non-torture source → `TakeProjectilePart` (`kPrecisionProjectileAge` 1.0 s). |
| Docs | CLAUDE.md (panel busy field, projectile paragraph), docs/authors/actions.md (status format), KNOWLEDGEBASE (APC entry: implemented, vfunc 0xBD, APC enabled in profile SkyrimNet SexLab), README (APC optional), notes body-part-detection.md status, CHANGELOG / CHANGELOG-player. |

**DLL not deployed.** `make dll` compiled and linked cleanly, but the post-build copy into
`SKSE/Plugins/Injury_Engine.dll` failed with "Permission denied", because SkyrimSE.exe was running and had the DLL loaded. The deployed DLL
is still the 10:10 build. **Quit Skyrim and run `make dll` again** (it only re-copies).

Node is not installed, so the JS was reviewed by eye only.

## Not yet tested (risks)

1. Panel: greyed actors not seen in game yet. SexLab's cascade greys out and blocks any leaf with `disabled`
   (SkyrimNet_SexLab index.html:7408–7410), so actor leaves behave like method leaves.
2. Projectile parts: nothing has run. Open questions: whether beams (Sparks, Lightning Bolt) give a bone or the capsule;
   whether arrows reach `HandleHealthDamage` with `physicalMelee` false (expected); creature bone names (no `nodes`).
3. A 1 s kept stash: a second shooter-to-victim arrow within 1 s whose own impact didn't map (capsule) reuses the
   previous part. Acceptable; revisit if logs show it.
4. Still open from 18: missed punch / slap landing, a start without Precision, creature `nodes`.

## Next

1. Quit Skyrim, run `make dll` (check `SKSE/Plugins/Injury_Engine.dll` has a new timestamp). Profile SkyrimNet SexLab,
   verbose logging on.
2. Panel: Nia → Coralyn punch 12+. TargetMenu on Nia: the torturer list shows `Coralyn (being tortured)` greyed out. Pick an idle
   torturer: the tortured list greys out `Nia The Nerd (torturing)`, and the default tortured is not Nia.
3. Bow: shoot an NPC in the head and in a leg → `projectile impact ... node 'NPC Head [Head]' -> part face`, and the narration
   names that part. Firebolt, Flames (the same part across ticks), Lightning Bolt (node or `capsule`?).
4. Fire torture: no `projectile impact` lines.
5. A punch torture with misses → `swing N missed (streak S), landing punching directly`.
6. Bring `Injury_Engine.log` + `Papyrus.0.log`; resume from `21-checkpoint.md`.
