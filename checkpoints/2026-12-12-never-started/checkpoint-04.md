# Checkpoint 04: the whip stalled after one lash, and the switch restarted Sven's songs

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-13-57-33/](logs/2026-12-12-13-57-33/)

## Goal

Continued from checkpoint-03. The user's report on the 13:56 test: Sven "put away drum, equipped knife, punched Nina. Ordered to switch to whip. Only hit Nina once."

## Findings

- **Punching worked.**
  - Bard songs stopped once: `Scene: Sven is a bard, bard songs stopped`.
  - Swings 1–11 landed, and the package stayed `FE05C827`.
- **The whip chain froze in a step in that never finished.**
  - Swing 5 lashed (HitFrame), then `2 swings missed at 60, stepping in to 40` ([Injury_Engine.log:713-714](logs/2026-12-12-13-57-33/Injury_Engine.log#L713)). No chain lines came after that.
  - Papyrus shows `swings:5 distance:0.571429m` (40 units) for 20+ s.
  - Cause: `Close()` waited for `d <= stepTo`, but `d` is the 3D distance and the glide moves x / y only, so it never arrived. While `closing` is set, the worker never re-swings.
- **Whip lashes counted as misses.** Only `NoteMeleeHit` set `swingHit`, so every two whip swings set off a new step in.
- **The method switch resumed the bard.**
  - `Finish("restart")` → `ResumeBard` → `Scene: Sven plays again`.
  - He started DrinkingSong02 and then Flute, sheathing and redrawing in between.
- **Knife at the start of a punch (cosmetic, not fixed).** `ArmTorture` empties the hands and then calls `DrawWeapon`. An NPC who draws with empty hands equips its best weapon, and `EnsureArmed` takes it away on the next tick.

## Changes (built 14:04: `SKSE/Plugins/Injury_Engine.dll`, `Scripts/Injury_Engine_TortureSlot.pex`; no shadow copy in overwrite)

- `StrikeChain.cpp`:
  - `Close()` counts the step in as arrived within `kArriveSlack` (3 units), or after `kGlideMax` (1.5 s, new `Chain::glideStart`). A timeout logs `step in ended at D (timeout, stop S)`.
  - `NoteSwingEnd`: a whip swing with a `hitFrame` counts as a hit.
- `Injury_Engine_TortureSlot.psc`:
  - New saved property `restart_bard`. `Finish("restart")` hands the stopped bard to the next `Begin` instead of resuming the songs.
  - `Begin` calls `StopAllSongs` at once when the bard is still the torturer or the victim (trace: `songs stay stopped (restart)`). Otherwise it resumes the songs, and it also resumes them on any refusal.
  - `Validate` resumes a `restart_bard` left on an inactive slot.
- Docs:
  - CLAUDE.md: the step-in sentence and the bard paragraph;
  - KNOWLEDGEBASE: the bard paragraph and the new "A glide toward a 3D distance never arrives";
  - CHANGELOG "Unreleased".

## Next

1. In game, at the Sleeping Giant while Sven plays:
   - Order him to punch Nia, then switch him to the whip.
   - Expect: no song between the two, the whip keeps lashing, and he plays again once the torture is stopped.
2. Logs to check:
   - `songs stay stopped (restart)`, and no `plays again` at the switch;
   - after each `stepping in`, a `stepped in` or `step in ended … (timeout)` line, with the swings still counting up;
   - no `2 swings missed` after whip swings that had a `HitFrame`.
3. Still open: the knife flash when a punch torture starts; the panel's "stop" default (from checkpoint-02).
4. If it works, commit everything.
