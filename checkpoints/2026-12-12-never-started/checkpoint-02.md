# Checkpoint 02: the bard scene blocked Sven's torture; the panel now selects "stop"

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-09-26-08/](logs/2026-12-12-09-26-08/)

## Goal

Continued from checkpoint-01. The user's report on the 09:20 test:
- Sven still could not start.
- Nina torturing Sven worked.
- With Nina torturing Sven, the torture panel did not default the method to "stop" when Nina was selected.

## Logs

The 09:20–09:26 test is [Papyrus.1.log](logs/2026-12-12-09-26-08/Papyrus.1.log). Its `Injury_Engine.log` was overwritten by a later game start (09:30–09:59, no torture) before the copy. The `Papyrus.0.log` / `Injury_Engine.log` in the folder come from that later session; see `MANIFEST.txt`. The DLL lines quoted below were read from the live log before it was overwritten.

## Findings

- **Give-up works.** Sven → Nia and Sven → Coralyn ended with `reason:gave_up` after 15.4 s and 15.3 s ([Papyrus.1.log:2851](logs/2026-12-12-09-26-08/Papyrus.1.log#L2851), [:2992](logs/2026-12-12-09-26-08/Papyrus.1.log#L2992)).
- **Cause found (log-proven).** Sven was in scene `SF_BardSongsInstrumentalDrum_00107512`, running its package `000FB904` ([Papyrus.1.log:2778](logs/2026-12-12-09-26-08/Papyrus.1.log#L2778), [:2919](logs/2026-12-12-09-26-08/Papyrus.1.log#L2919)).
  - A scene package beats the ActorUtil hold override, so re-applying the override did nothing.
  - The DLL log showed what that did to every swing: each ended 0.2–0.66 s after `attackStart` with `no HitFrame`, and `weaponSheathe` / `WeapEquip_Out` events kept coming during the swings.
  - `draw (stall) package:000FB904 / FF000B7F` came over and over.
- **Nina → Sven is fine.** Every swing ended after 0.7–0.85 s with a `HitFrame`. No `KeepHold` line appeared, and her package was the hold, `FE05C827`.
- **Panel cause.** The menu was opened on Coralyn and Nina was defaulted as torturer. `TortureStatus(Nina)` answered `Torturer|…|78993` (Sven) ([Papyrus.1.log:3201](logs/2026-12-12-09-26-08/Papyrus.1.log#L3201)). `applyTorturerStatus(st, keepTortured=true)` selected "stop" only when the running victim was the menu's actor, so "stop" was offered but not selected.

## Changes (built 10:00: `Scripts/*.pex`; DLL unchanged; no shadow copy in overwrite)

- `Injury_Engine_TortureSlot.psc`, new `StopScenes` / `StopScene`:
  - `Scene.Stop()` on the scene the torturer or the victim is in, then `EvaluatePackage`.
  - Traced once per scene: `scene: <name> (torturer|victim) was in <scene>, stopped`, using the members `last_scene` / `last_victim_scene`, reset in `Begin` and `Validate`.
  - Called in `Begin` before the hold override, and in `KeepHold` on every tick, because the bard quest restarts its songs.
- `PrismaUI/.../injury_engine_torture.js` `applyTorturerStatus`:
  - A torturing torturer always gets "stop" selected.
  - With `keepTortured`, the menu's actor stays the tortured, so picking a method restarts the torture onto it.
- Docs:
  - CLAUDE.md flow (`KeepHold`, panel "stop");
  - `docs/authors/actions.md`;
  - CHANGELOG "Unreleased";
  - new KNOWLEDGEBASE entry: "A scene's package beats ActorUtil package overrides".

## Not yet tested

- Sven whipping Coralyn while the bard song plays: is the scene stopped, does he keep the whip out, do lashes land?
- Whether the bard quest restarts the drum scene mid-torture, and whether the per-tick stop holds up.
- The panel defaulting to "stop", and a switch to a method starting a torture on the menu's actor.
- The `XPMSE fnis_aa` errors still come on every equip. They look harmless now that the scene explains the failure.

## Next

1. In game:
   - Order Sven to whip Coralyn (or Nia) while the Riverwood bard song plays.
   - Expect him to stop drumming, keep the whip out, and land lashes, with no "could not start torturing" notification.
2. In game:
   - While someone is torturing, open the TargetMenu on an uninvolved actor and choose Torture.
   - The torturer shows the running one, and method shows "stop".
   - Switching the method to whip offers a start on the menu's actor.
3. Next session:
   - Copy the logs right after the test, before restarting the game: a restart overwrites `Injury_Engine.log`.
   - Read the `scene:` trace and Sven's swing lines (`swing N ended after … HitFrame`).
4. If it works, commit (give-up timer, KeepHold, scene stop, panel default).
