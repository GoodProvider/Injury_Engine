# Torture panel checkpoint 26 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The work from checkpoints 01–25 and
review-02 is still uncommitted in the same tree.

## Goal

Check the results of the checkpoint 25 tests and fix what failed.

## Test results (checkpoint 25 Next)

| # | Test | Result |
|---|---|---|
| 2 | `part graph` per group, no `within` warning | **Pass** (log check): 19 `part graph: N links` lines, no warning or error |
| 3 | Last ticks of a free Torture Frostbite stay on the leg | **Fail**, see Findings |
| 4 | Small parts first, torture (back -> nipples, face -> lips) | Verified by the user |
| 5 | Small parts first, real damage | Verified by the user |
| 6 | Sexual parts off: the spill is unchanged | Verified by the user |
| 7 | Frost torture action; Firebolt / Ice Spike part | Verified by the user |

## Findings

Logs: [logs/2026-11-29-13-26-41/](logs/2026-11-29-13-26-41/) ([Injury_Engine.log](logs/2026-11-29-13-26-41/Injury_Engine.log)).

- Free Torture Frostbite (FE05C817) by the player on Coralyn (29000D95). The last impact is `left leg` at 13:12:48
  (line 966), and every tick up to then landed on the legs.
- 13:12:49–13:12:51: no log lines at all (no ticks, `scan effects` or overlay pushes). The game was paused.
- The ticks resumed at 13:12:51 (line 1079) with no new impact. The first one landed 4 points (the 0.5 s cap × 8
  `points_per_second`, as designed) on right leg, back, right arm and right arm, and the later ones went to random
  parts. The "again" line (line 1207) reads "right arm, back and right leg".
- Cause: the projectile stash was aged with `steady_clock`, so the pause used up the 3 s `kTortureProjectileAge`.

## Results (built, not yet tested in game)

- [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) `GameSeconds()`: `GetCurrentGameTime() * 86400 /
  GetTimescale()`, i.e. seconds of running play (real time if there is no calendar or the timescale is 0). The
  projectile stash (`NoteImpact`, `TakeProjectilePart`) uses it. An age below -1 s (game time moved back) drops the
  stash. The melee stash stays on real time.
- [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp): comment on the projectile ages. The values are unchanged (1 s, torture 3 s).
- Docs: CLAUDE.md (Precision paragraph), CHANGELOG.md, CHANGELOG-player.md, KNOWLEDGEBASE.md (`steady_clock`
  windows count paused time).
- `make dll` OK -> `SKSE/Plugins/Injury_Engine.dll` 13:26. No Papyrus, ESP or JSON change.

## Not yet tested (risks)

1. The pause fix itself.
2. Waiting or sleeping moves game time forward: the stash ages out, as it should.
3. Carried: Lightning Bolt, a start without Precision, creature `nodes` (waiting for a log pass with
   `precision hit ...` lines on creatures).

## Code left

None from the checkpoint 24–26 list, apart from the creature `nodes` data, which needs in-game logs first.

## Next

1. Deploy check: `SKSE/Plugins/Injury_Engine.dll` 13:26, with no stale copy in the MO2 overwrite. Use profile
   SkyrimNet SexLab with verbose logging on.
2. Free Torture Frostbite at an NPC's leg for about 2 s, press Esc and wait 5 s or more, then resume and release.
   Every `hit ... frost part:` line after the resume should say the leg, and the "again" event should name one part.
3. The same without a pause: the last ticks stay on the leg.
4. Regression: an arrow lands on its impact part; real Flames follows the latest impact.
5. Optional: hit a few creatures (wolf, troll, dragon) with a sword under Precision to collect `precision hit`
   node lines for creature `nodes`.
6. Bring `Injury_Engine.log` and `Papyrus.0.log`, and resume from `27-checkpoint.md`.
