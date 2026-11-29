# Torture panel checkpoint 11 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–10 and
review-02 is still uncommitted in the same tree.

## Goal

Second attempt after checkpoint 10: Coralyn tortured Nia through `Torture_Target`. Nia kept walking away and Coralyn
never hit her. User request: **when a torture starts, the victim stands still and plays the cower idle until the torture
stops or the victim falls down.**

## Findings

Logs: [logs/2026-11-28-17-45-47/](logs/2026-11-28-17-45-47/) ([MANIFEST.txt](logs/2026-11-28-17-45-47/MANIFEST.txt)).

- The DOM fix from 10 works: `TortureTarget: Coralyn may not hold weapons (Diary of Mine), using punching`
  ([Papyrus.0.log:1398](logs/2026-11-28-17-45-47/Papyrus.0.log)). There was no lent whip and no equip loop. The panel
  shows `!whip,!slap,punch` for Coralyn (1343).
- No hit landed. Every punch logged `StrikeOnce: no attackStop within 1.5 s` and `code:0` (1474, 2890, 2903, 2916).
  The distance grew to 2.38 m and then 4.0 m (1475, 2917), and
  [Injury_Engine.log](logs/2026-11-28-17-45-47/Injury_Engine.log) has no punching hit at all.
- Cause 1: `Torture_Target` never held the victim. The still package 0x828 was applied only by torture slots.
- Cause 2: `Torture_Target` used the Papyrus `StrikeOnce` (one `attackStart` per strike). No swing played. The slots'
  DLL strike chain was verified for punches in 09.
- Cower: Skyrim.esm IDLE `IdleCoweringLoose` 0x0EFC68, anim event `IdleCowering`, no conditions. Exit:
  `IdleForceDefaultState`.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) / [.h](../../SKSE_Source/include/StrikeChain.h), [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp), [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) | `StartStrikes(..., reach, maxSwings = 0)`. With maxSwings > 0 the chain sends no swing after the last one and ends itself on that swing's `attackStop`, or 1.5 s after it. Debug line `strike chain …: done after N swings (attackStop / timeout)`. The slots still pass 0 (endless) |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | New `HoldVictim` / `Cower` / `KeepCowering` / `ReleaseVictim` / `InSexScene`. These act on NPC victims only: override 0x828 plus `IdleCowering`, re-sent every 3 s (`COWER_REFRESH`, StorageUtil `injury_engine.cower_time`), skipped while dead, bleeding out or in a SexLab / OStim scene. Release sends `IdleForceDefaultState` unless the victim is downed, and keeps a victim another slot still holds. Held victims are listed in `injury_engine.held_victims`, and `ReturnLentWhips` releases them on load. `TortureTarget`: `HoldVictim`, `WalkTo`, then `StartStrikes(..., strikes)` and a poll of `IsStriking` every 0.2 s (cap strikes × 3 s + 3 s, walks again beyond 2 × reach), then `StopStrikes`, `DisarmTorture`, `ReleaseVictim`. Verbose `swings:N/M`. Removed: `StrikeOnce`, `WaitAttackStop`, `DrawAndWait`, `OnAnimationEvent` and their keys |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `Begin` → `HoldVictim`, `Tick` → `KeepCowering`, `Finish` → `ReleaseVictim`, `Validate` → `HoldVictim` (the idle is not saved) |
| Docs | CLAUDE.md, `docs/authors/actions.md`, `docs/developers/papyrus.md`, KNOWLEDGEBASE.md (cower quirk), CHANGELOG.md, CHANGELOG-player.md |
| Build | `make dll`: OK (17:46). `make papyrus`: no errors (17:48). No ESP or JSON change |

## Not yet tested (risks)

1. Re-sending `IdleCowering` every 3 s while the victim already cowers may restart the loop (a visible pop). If so,
   re-send only after a hit or after getting up.
2. A crouched victim might make melee swings whiff. The glide stops at about 1 m.
3. The Wait package may play its own idles over the cower between refreshes.
4. `Torture_Target` with the whip now lashes only on a real `HitFrame` (no "lash anyway" fallback). A swing that never
   plays lands nothing.
5. Carried over from 10: decorator cache on the first prompt, `_any` lists for a slave torturer, other outfit managers.
   From 09: melee and spell aim on a kneeling victim. From 07: follower victim combat on punches, low Magicka cost.

## Next

1. Make sure MO2 loads this folder's `Scripts/*.pex` and `SKSE/Plugins/Injury_Engine.dll` (no stale copies in
   overwrite). Verbose logging on.
2. Torture_Target: Coralyn punches Nia (3 strikes). Expected: Nia stops and cowers in place, three swings
   (`strike chain: swing 1..3`, `done after 3 swings`), `punching` hits in Injury_Engine.log, then Nia stands up.
3. TargetMenu → Torture (punch, then fire): the victim cowers from the start and cowers again after hit staggers. When
   they collapse they stay down with no cower. Stop: they stand up.
4. Save and load mid-torture: the victim cowers again. Save during a Torture_Target action and load: the victim is not
   left frozen.
5. Player as victim: no forced idle, the torture works as before.
6. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `12-checkpoint.md`.
