# Checkpoint 06: whip drift misses and bystander lashes

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-14-16-40/](logs/2026-12-12-14-16-40/)

## Goal

Continued from checkpoint-05. The user's report on the 14:15 test:
- The punch on Nina worked.
- The switch to whip on Nina worked.
- "more then 50% of whips missed, because nina was ducking and the whip went over nina's head".

## Results (checkpoint-05 changes)

- Panel switch kept the victim: `Begin: Bob: Sven -> Nina whipping` ([Papyrus.0.log:2897](logs/2026-12-12-14-16-40/Papyrus.0.log#L2897)).
- No stale chain on the old method after `finish ... reason:restart` ([:2883](logs/2026-12-12-14-16-40/Papyrus.0.log#L2883)).

## Findings

- **Drift, not pitch.**
  - The pitch was written (-36 to -54 deg) while Nina was low.
  - Whip contact (`hit event ... whip:true`) came at 0.75–1.17 m.
  - Sven drifted to 1.265 m. That is under the 95-unit reach, so no step in came ([Papyrus.0.log:2994-3057](logs/2026-12-12-14-16-40/Papyrus.0.log#L2994)).
  - Swings 9–19 never touched Nina ([Injury_Engine.log:707-776](logs/2026-12-12-14-16-40/Injury_Engine.log#L707)).
  - After the `stepping in 95 -> 45` at swing 25, four contacts came in a row ([:883-965](logs/2026-12-12-14-16-40/Injury_Engine.log#L883)).
- **Why there was no step in:** `NoteSwingEnd` counted a whip `HitFrame` as a hit, and every whip swing has one.
- **Bystander.**
  - 10 swings struck Embry (0003550C), who got whipping wounds and narration ([Papyrus.0.log:3039-3150](logs/2026-12-12-14-16-40/Papyrus.0.log#L3039)).
  - From about 14:16:01 the HitFrame lashes (`Lash: [v]`) stopped too, and every lash came from ENCH contact.
  - Likely cause: a stale `in_action` stamp. `LashEffect` then *unset* the flag, and after that `OnLashQueue` dropped every HitFrame lash. This is inferred, not proven line by line.
- **User decision:** ignore whip contact on non-victims only while a torture slot drives the torturer. Free whipping still hurts anyone it touches.
- **Side observation (not changed):** Nina's whip wounds were "fully healed" within seconds between lashes ([Papyrus.0.log:2946](logs/2026-12-12-14-16-40/Papyrus.0.log#L2946), [:2986](logs/2026-12-12-14-16-40/Papyrus.0.log#L2986), [:2999](logs/2026-12-12-14-16-40/Papyrus.0.log#L2999)). Check whether the new healing defaults mean this.

## Changes (built 14:24: `SKSE/Plugins/Injury_Engine.dll`, `Scripts/*.pex`; no shadow copy in overwrite)

- `SKSE_Source/src/StrikeChain.cpp`:
  - `NoteSwingEnd`: a whip swing counts as a hit only on real contact with the victim (`swingHit`). The HitFrame lash still lands on every swing.
  - `Attack` drift guard: a melee chain more than `kDriftSlack` (15) units past `StepTo` glides in before swinging. It is skipped right after a glide ("in reach"), so a blocked glide that timed out still swings.
- `Injury_Engine_LashEffect.psc`: returns at once when `Injury_Engine_Torture.IsTorturing(caster)`. It no longer touches `in_action` for a slot torturer.
- `Injury_Engine_Main.psc`: new `IsSlotTorturer`. `OnLashQueue` also accepts a slot torturer whose `in_action` was lost.
- Docs:
  - CLAUDE.md (Flow, Running tortures);
  - CHANGELOG Unreleased (the old "HitFrame counts as a hit" sentence is removed);
  - KNOWLEDGEBASE "Whip drift and missed swings";
  - `notes/precision/crouched-victim-misses.md` §5.

## Not yet tested

- All of the changes above.

## Next

1. In game, at the Sleeping Giant with Embry nearby: order Sven to whip Nina (punch first, then switch). Watch whether the whip reaches her while she ducks.
2. Logs to check:
   - Injury_Engine.log: `drifted to ..., stepping in to ...` and `2 swings missed ... stepping in`, and `hit event target:FE04F894 ... whip:true` on most swings.
   - Papyrus.0.log: a `Lash: [v] Sven -> Nina` line for every swing, and no `OnLash: Sven -> Embry`.
3. Free whipping with no torture running should still wound whoever it hits.
4. Still open:
   - the knife flash at the start of a punch torture;
   - the fast "fully healed" between lashes.
5. If it works, commit everything.
