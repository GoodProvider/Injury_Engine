# Torture panel checkpoint 04 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The work from checkpoints 01–03 and
review-02 is still uncommitted in the same tree.

## Goal

A running torture that you can see. In-game test of checkpoint 03: TargetMenu → Torture, Nia The Nerd (torturer) →
Coralyn, whip, then Stop. The user's report:

- Nia got the whip and equipped it. Hits were narrated, but no swing was seen hitting Coralyn.
- Nia put the whip away between strikes. She should keep it out until the torture ends.
- Wanted: a quick burst of 2–5 hits, a tick of rest, then another burst.

## Findings

Logs: [logs/2026-11-28-08-49-51/](logs/2026-11-28-08-49-51/) ([MANIFEST.txt](logs/2026-11-28-08-49-51/MANIFEST.txt)).

- The checkpoint 03 approach path works. [Papyrus.0.log:1148](logs/2026-11-28-08-49-51/Papyrus.0.log) shows the first
  tick at 1.32 m (within the 120-unit whip reach) with `holding:False`, and the first lash came 1 s later (line 1355).
- Strikes came far apart. There was a tick at 08:28:39 (line 1381), but the next lash came at 08:28:53 (line 1382),
  14 s inside a single `StrikeOnce`. That is Papyrus `Wait` latency: XPMSE `fnis_aa` errors spam the log on every
  equip and camera event (lines 1140–1354).
- No visible hit. `StrikeOnce` sent `attackStart` 0.6 s after `DrawWeapon`, while the draw animation was still playing,
  so the attack was dropped. `Main.Lash` then fired on a 0.45 s timer anyway.
- The whip was sheathed, not unequipped. There is no `OnObjectUnequipped` on Nia (24005902) between 08:28:35 and the
  Stop at 08:29:11. PACK 0x827 had no `WeaponDrawn` flag.
- A strike landed after Stop. `finish ... stopped by Bob` at 08:29:09 (line 1406) was followed by a lash at 08:29:10
  (line 1407), then `GetDisplayName() on a None object` in `TortureSlot.Tick` (lines 1448–1456).

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [TortureHold PACK](../../Spriggit/Injury_Engine/Packages/) 0x827 | Added flag `WeaponDrawn` (`make esp` done) |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `DrawAndWait` (polls `IsWeaponDrawn`, then waits 0.3 s). `StillStriking` (requires `injury_engine.in_action`; checked before the draw, after the draw, and before the lash). The whip lash now waits for the `HitFrame` animation event: `RegisterForAnimationEvent`, and the new `OnAnimationEvent` stamps StorageUtil `injury_engine.hit_frame`. After a 1.5 s timeout it lashes anyway and writes an always-on `no HitFrame` trace. `StrikeOnce` returns -1 when the strike was stopped |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | Each tick within reach strikes in a burst of `RandomInt(BURST_MIN 2, BURST_MAX 5)`, `STRIKE_GAP` 0.9 s apart. Spells cast once. The burst stops early on -1, on leaving reach, or when `!active`. Then `STRIKE_INTERVAL` 2 s of rest. `Tick` uses local `target` / `src`. New verbose trace: `burst n/N code: distance:` |
| Docs | CLAUDE.md, `docs/authors/actions.md` (also fixed the stale pinch / `Main.Torture` line), a new KNOWLEDGEBASE paragraph (visible strikes), CHANGELOG.md, CHANGELOG-player.md |
| Build | `make esp` OK, and `make papyrus` compiled 7 files with no errors. No DLL change |

## Not yet tested (risks, each with a fallback)

1. Whether `HitFrame` reaches the quest script for an NPC's whip swing. If `no HitFrame` shows on every strike, try
   the event names `weaponSwing` or `preHitFrame`, or fall back to a fixed delay measured from the swing.
2. Whether `WeaponDrawn` on a Wait override keeps a follower's weapon out. If not, call `DrawWeapon` at the start of
   every burst (this already happens through `DrawAndWait`, but it costs the draw time).
3. A 0.9 s gap may be shorter than the whip's attack animation, so `attackStart` could be dropped mid-swing. If strikes
   in a burst are skipped (fewer swings seen than `burst n/N` lines), raise `STRIKE_GAP` to 1.2.
4. Papyrus lag in this load order (XPMSE / FNIS errors) can still stretch bursts. That comes from the load order, not
   from this mod.
5. All the checkpoint 03 risks for slap / punch / spells and for save / load mid-torture still stand.

## Next

1. Launch Skyrim with verbose logging on. Make sure MO2 loads the new `Injury_Engine.esp` and `Scripts/*.pex` (nothing
   stale in overwrite).
2. TargetMenu on Coralyn → **Torture**, torturer Nia, **whip**, Start. Expected: Nia keeps the whip drawn, and each
   tick logs `burst 1/N … N/N` (N from 2 to 5), each followed by a swing you can see connecting as the impact plays.
   There should be no `no HitFrame` trace.
3. Press **Stop**. There should be no lash after `finish` and no None error. Nia sheathes, the whip is taken back and
   she follows again.
4. Repeat with **punch**, **slap** (bursts of real hits) and **fire** (one cast per tick).
5. Run `Torture_Target` through SkyrimNet: the whip swings should be visible and timed with the lash.
6. Bring `Papyrus.0.log`, `Injury_Engine.log` and `Magelight.log`, then resume from `05-checkpoint.md`.
