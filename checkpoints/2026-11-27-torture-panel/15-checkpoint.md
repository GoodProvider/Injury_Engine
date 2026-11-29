# Torture panel checkpoint 15 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–14 and
review-02 is still uncommitted in the same tree (plus `../SkyrimNet_SexLab` YAMLs + CHANGELOG from 13).

## Goal

From the 2026-11-29 play test (Nia The Nerd torturing Coralyn):
1. The whip stopped hitting: detect it and step the torturer in; stand a bit closer from the start.
2. The victim was in a "crotch" pose (Diary of Mine `cover_self`) and the whip kept missing: aim the swing down.
3. Victim pose: cower for the first 50% of the torture, then the covering pose for the last 50%.

## Findings

Snapshot [logs/2026-11-29-08-43-32/](logs/2026-11-29-08-43-32/) ([MANIFEST.txt](logs/2026-11-29-08-43-32/MANIFEST.txt)):
- Checkpoint 14's collapse fix works: [Injury_Engine.log:4894](logs/2026-11-29-08-43-32/Injury_Engine.log#L4894)
  `downed Coralyn ... bleedout` (08:41:46) and [Papyrus.0.log:3102](logs/2026-11-29-08-43-32/Papyrus.0.log#L3102)
  `finish ... Shock reason:collapsed` in the same second; the `action.end_collapsed` line went out
  ([Injury_Engine.log:5371](logs/2026-11-29-08-43-32/Injury_Engine.log#L5371)). One `stood up, back into bleedout`
  3 s later ([5376](logs/2026-11-29-08-43-32/Injury_Engine.log#L5376)), not repeated.
- Short tortures work: fire `strikes:3` ended `reason:Done` after 4.5 s ([Papyrus.0.log:2505](logs/2026-11-29-08-43-32/Papyrus.0.log#L2505)).
- Whip miss: distance crept from 0.97 m to 1.35 m, the chain glided in to 70 units once
  ([Injury_Engine.log:648-652](logs/2026-11-29-08-43-32/Injury_Engine.log#L648)), then drifted to 1.26 m (under the
  95-unit reach, so no glide). From swing 27 on (08:38:36) no `hit event` and no HitFrame lash
  ([Injury_Engine.log:743-792](logs/2026-11-29-08-43-32/Injury_Engine.log#L743), Papyrus.0.log 2406-2422) while the
  swings went on until the next torture replaced it (`reason:restart`, 2442).
- The "crotch" pose: DOM gesture `cover_self` at [Papyrus.0.log:2272](logs/2026-11-29-08-43-32/Papyrus.0.log#L2272)
  (08:38:28). DOM plays a random entry of `DOMIdleFemaleCovering` (`PAH Diary Of Mine/SKSE/Plugins/StorageUtilData/
  Diary Of Mine/Animations.json:211`); which one Coralyn got is not logged.

## Results (DLL built 08:52, Papyrus compiled 08:53; not tested in game)

| Part | Change |
|---|---|
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) / [.h](../../SKSE_Source/include/StrikeChain.h) | Glide stop 55 units (was 70). Miss detection: a swing (attackStart → attackStop) with no real hit counts as a miss; 2 in a row glide the torturer in to a stop 10 units closer each time, down to 40 (verbose `2 swings missed at N, stepping in to M`). Low victim (chest node `NPC Spine2` under 0.45 of its bound height): stop 10 units closer and `SetLooking` pitch down at `NPC Pelvis` before each swing (verbose `victim ... is low, aiming down`); level again on `Stop`. |
| [Classifier.cpp](../../SKSE_Source/src/Classifier.cpp) | Hit sink calls `StrikeChain::NoteMeleeHit(cause, target)` for non-spell, non-projectile hits. |
| [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) / `.h`, [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp), [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) | Native `TortureProgress(actor)`: 0 = full health / no torture, 1 = the torture bleedout line (same health read as `UpdateBleedout`). |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `Cower` picks the pose via `VictimPose`: `IdleCowering` below progress 0.5, else (DiaryOfMine.esm loaded) `DOMZaZCoverSelfF` / `DOMZaZCoverSelfM` by sex; StorageUtil `injury_engine.cower_pose`; `KeepCowering` sends a pose change at once; trace `Cower: <name> pose:<event> progress:<n>` on each change; `ReleaseVictim` clears the key. |
| Docs | CLAUDE.md (cower, glide), KNOWLEDGEBASE "Whip drift and missed swings", CHANGELOG.md, CHANGELOG-player.md |

## Not yet tested (risks)

1. `SetLooking` pitch: whether vanilla melee hit detection uses an NPC's pitch is unknown; distance is the proven lever.
   If the victim's pose is not detected as low (chest share ≥ 0.45 while covering), only the miss step-in applies.
2. The 40-unit closest stop may overlap the capsules (SetPosition ignores collision); watch for clipping or the victim
   being shoved.
3. `DOMZaZCoverSelfF` may not be the exact pose seen in the play test (DOM picks one of eight). If it looks wrong,
   swap `COVER_EVENT_FEMALE` / `_MALE` in Actions (e.g. `DOMZaZAPCSHFA1`).
4. Re-sending the covering pose every 3 s restarts its loop (the cower already does this).
5. Checkpoint 13 risks 1–4 (e.g. the missing GLOB when SkyrimNet_SexLab runs without Injury_Engine) were not
   re-checked; the in-game items from 13 / 14 are confirmed (Next 6).

## Next

1. MO2 loads this folder's `SKSE/Plugins/Injury_Engine.dll` and `Scripts/*.pex`; verbose logging on.
2. Start a 12+ whip torture on an NPC and let it run to the collapse.
3. `Injury_Engine.log`: `stepping in to` lines after misses, and lashes (`hit event ... whip:true`) resuming; distance
   in the `TortureSlot` traces stays under ~1.1 m.
4. `Papyrus.0.log`: `Cower: <victim> pose:IdleCowering` at the start, `pose:DOMZaZCoverSelfF` once halfway to the
   collapse; the victim visibly covers herself; still `reason:collapsed` at the end.
5. If DOM's own `cover_self` gesture fires, `victim ... is low, aiming down` should appear and hits should keep landing.
6. Confirmed by the user (2026-11-29 play test): the victim stays down until healed, a new torture on a downed victim is
   refused, TargetMenu / YAML hits 3 / 9 / many work, SkyrimNet_SexLab's Whip actions are hidden. Nothing left open from
   checkpoints 13 / 14 beyond the risks above.
7. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `16-checkpoint.md`.
