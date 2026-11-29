# Torture panel checkpoint 05 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–04 and
review-02 is still uncommitted in the same tree.

## Goal

A running torture you can watch. In-game test of the checkpoint 04 build: TargetMenu → Torture, Nia The Nerd (torturer) →
Coralyn, whip, then Stop. The user reported:

- Nia got the whip, equipped it, put it away, equipped it again, and only then hit Coralyn. She shouldn't keep
  drawing and putting the weapon away.
- The loop went hit, tick with nothing, hit, tick with nothing. Wanted: Nia hits again and again, as fast as she can,
  until Stop.

## Findings

Logs: [logs/2026-11-28-09-01-42/](logs/2026-11-28-09-01-42/) ([MANIFEST.txt](logs/2026-11-28-09-01-42/MANIFEST.txt)).
The `.pex` and `.esp` files are from 08:50 and the test ran at 08:53, so the checkpoint 04 build was loaded.

- **Draw, sheathe, draw at the start.** `ArmTorture` called `DrawWeapon` at 08:53:20
  ([Papyrus.0.log:1378](logs/2026-11-28-09-01-42/Papyrus.0.log)). The first tick was at 1.90 m, beyond the 120-unit
  (1.7 m) whip reach, so the slot approached (lines 1380–1381). The hold package was off, so the follower package
  sheathed. The tick at 1.51 m (line 1435) drew again, and the first lash came at 08:53:27 (line 1436). There was no
  `OnObjectUnequipped` on Nia (24005902) during the torture, only `OnObjectEquipped` (line 1385). The weapon was
  sheathed, not unequipped.
- **The reach check flips back and forth.** After strikes the distance drifted from 1.51 m to 2.26 m (lines 1447, 1463),
  so the slot lifted the hold, approached and sheathed again (lines 1463–1465, and 08:56:01 line 1807–1808).
- **Bursts and rest.** In a burst, strikes came 2–5 s apart (lines 1531–1576), then 2 s of rest plus the tick.
  That is the "hit, tick nothing" rhythm.
- **HitFrame works.** Only the first two strikes, each right after a draw, hit the 1.5 s `no HitFrame` timeout
  (lines 1436, 1470). Every later lash was timed by the event. This answers checkpoint 04 risk 1.
- **Stop was clean.** `finish … stopped by Bob` at 08:56:15 (line 1862) had no later lash from Nia and no None error.
- Bob (the player) was whipping Coralyn and Nia at the same time (from line 1604 on). That explains the extra `OnLash`
  lines, and it is not a bug.
- The gap from 08:54:03 to 08:55:37 (lines 1576–1588) is a game pause or menu, not the mod.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | Bursts and rest removed (`BURST_MIN` / `BURST_MAX` / `STRIKE_INTERVAL` are gone). `Tick` returns the next delay. Within reach it makes one `StrikeOnce`, and the next tick follows after `STRIKE_GAP` 0.1 s. While approaching it polls every `APPROACH_POLL` 0.5 s. Hysteresis: once holding, the slot walks back only beyond `Actions.LeaveReach` (1.5 × reach). A gap over `MAX_STEP` 30 s counts as a load. New verbose trace: `strike code: took: distance: elapsed:` |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `ArmTorture` no longer draws: the first `StrikeOnce` draws once in reach. New `LeaveReach`. `StrikeOnce` (whip, slap, punch) registers `attackStop`, and `OnAnimationEvent` stamps StorageUtil `injury_engine.attack_stop`. The new `WaitAttackStop` waits up to 1.5 s for the swing to end (verbose `no attackStop` trace). `Torture_Target` waits 0.2 s between strikes instead of 0.75 s |
| Docs | CLAUDE.md (running tortures, `StrikeOnce`), `docs/authors/actions.md`, CHANGELOG.md, CHANGELOG-player.md, KNOWLEDGEBASE "Visible strikes" points (5) and (6) |
| Build | `make papyrus` compiled 7 files with no errors. No ESP or DLL change |

## Not yet tested (risks, each with a fallback)

1. Whether `attackStop` reaches the quest script for an NPC swing. If `no attackStop` shows on every strike (verbose),
   each strike costs the 1.5 s timeout. That is still continuous, just slower. Fallback: try `weaponSwing` + a short
   wait, or lower `ATTACK_STOP_TIMEOUT`.
2. Whether `attackStart` sent 0.1 s after `attackStop` is accepted every time. If strikes are skipped (lashes without a
   swing you can see), raise `STRIKE_GAP` to 0.3.
3. Whether a 1.5 × reach hysteresis is enough. If Nia still walks off and sheathes mid-torture, look at the
   `approaching … distance:` traces and raise the factor, or keep the hold on while approaching.
4. Spells still cast 1.2 s per tick and recast at once, so the cast may look choppy. Fallback: keep one cast going and
   interrupt it only at `Finish`.
5. The Papyrus `Wait` lag in this load order (XPMSE `fnis_aa` spam) can still stretch strikes.
6. All the checkpoint 03 risks for slap / punch / spells and for save / load mid-torture still stand.

## Next

1. Make sure MO2 loads this folder's `Scripts/*.pex` (built 2026-11-28 ~09:05), with no stale copy in overwrite. Keep
   verbose logging on.
2. Start the torture far enough apart that Nia has to walk (more than 2 m): TargetMenu on Coralyn → **Torture**,
   torturer Nia, **whip**, Start. Expected: she walks over with the weapon away, draws once at Coralyn, then swings
   again and again with no pauses and no sheathing. Each swing logs `strike code: took:` (about 1–2 s each), with no
   `no attackStop`.
3. Press **Stop**. Expected: no lash after `finish`, Nia sheathes, the whip is taken back and she follows again.
4. Repeat with **punch**, **slap** and **fire**.
5. Run `Torture_Target` through SkyrimNet. The strikes should follow each other quickly.
6. Bring `Papyrus.0.log`, `Injury_Engine.log` and `Magelight.log`, then resume from `06-checkpoint.md`.
