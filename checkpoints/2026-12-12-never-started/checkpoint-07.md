# Checkpoint 07: torturer stabs the victim after the torture ends

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-14-37-13/](logs/2026-12-12-14-37-13/)

## Goal

Continued from checkpoint-06. The user's report on the 14:28 test:
- The punch worked.
- The whip worked.
- "After whip stopped Sven equipped knife and attacked Nina."

## Results (checkpoint-06 changes, 14:24 build)

- Whip on a ducking Nina worked (user report).
- The drift guard and the bystander lash fixes were not checked line by line: the 14:28 logs are gone (see below).

## Findings

**Log note.** The 14:28 session's live logs were read in place during plan mode and then overwritten by a game restart at 14:31 before they could be snapshotted. The figures below come from that in-place read. The snapshot `2026-12-12-14-37-13` holds the later 14:31–14:34 session, which also ran the 14:24 build.

**Cause: the torture gives the weapons back while the last swing is still in the air.**
- 14:28 (in-place read):
  - `swing 32` was sent, then `stop after 32 swings`, in the same second as `finish: Sven -> Nina whipping reason:stopped by Bob`.
  - `Finish` → `DisarmTorture` took the whip back and re-equipped Sven's Iron Dagger (0x1397E). `SheatheWeapon` does nothing mid-attack.
  - The open swing then hit twice: unarmed on bystander Alvor (torture `punching`, calmed) and with the dagger on Nina (real `piercing`).
  - The dagger hit is hostile and no calm covered it, so the game's combat AI stabbed Nina again at 14:28:04, :06, :07 and :12. No strike chain was running.
- 14:34 snapshot, the same pattern without the dagger: `swing 12 ... (stall)`, `stop after 12 swings`, then an unarmed hit event from Sven at once ([Injury_Engine.log:1237-1239](logs/2026-12-12-14-37-13/Injury_Engine.log#L1237)), with `finish` at [Papyrus.0.log:3060](logs/2026-12-12-14-37-13/Papyrus.0.log#L3060).

**Side observations (not changed):**
- In the 14:34 session, `hit event target:0009DCF9` comes from Sven on almost every swing: fists, then whip ([Injury_Engine.log:359-1239](logs/2026-12-12-14-37-13/Injury_Engine.log#L359)). It never gets wounds, so it is probably not a living actor (furniture or a bystander's ref?). Worth identifying.
- The fast "fully healed" is still there. Nina's whip wounds went from 10 points to healed in about 4 s after the stop ([Injury_Engine.log:1278](logs/2026-12-12-14-37-13/Injury_Engine.log#L1278)), through `convert ... excess` steps. It happened during the punch torture too (lines 622, 945, 1029).

## Changes (built 14:36: `SKSE/Plugins/Injury_Engine.dll`, `Scripts/*.pex`; no shadow copy in overwrite)

- `SKSE_Source/src/Papyrus_Engine.cpp` + `Injury_Engine_Engine.psc`: new native `IsSwinging(Actor)`, true while the attack state is not `kNone`.
- `Injury_Engine_TortureSlot.psc` `Finish`:
  - after `StopStrikes`, waits 0.2 s, then while `IsSwinging` waits up to 2 s, before `DisarmTorture`. Traces `swing ended after Ns` when the wait was longer than that.
  - after the disarm: if the torturer and victim target each other in combat, calls `StopFighting` on both, with a trace.
  - new `finishing` flag while `Finish` runs. `Torture.FreeSlot` skips such a slot, and `Validate` clears the flag.
- Docs: CLAUDE.md (Running tortures), CHANGELOG Unreleased, KNOWLEDGEBASE "Disarm mid-swing".

## Known limit

During the wait the torturer is no longer `IsTorturing`. A new order for the same torturer in those ≤ 2 s would take another slot while this `Finish` still disarms. A restart (method switch) is not affected: it calls `Finish` and `Begin` in sequence.

## Not yet tested

- Everything above, and the checkpoint-06 changes (drift step in, bystander lash ignore), at line level.

## Next

1. In game: Sven whips Nina, Bob stops it from the panel. Watch whether Sven only sheathes and puts his dagger back, without stabbing anyone. Do it twice. Also try a punch → whip switch.
2. Logs to check:
   - Papyrus.0.log: `Finish: Sven swing ended after ...`. There should be no `were fighting after the torture` line, or one if a late hit happened.
   - Injury_Engine.log: no `piercing` / `hit event` from 00013491 on Nina after `stop after N swings`.
3. Identify 0009DCF9 from the logs or the console (`prid 9DCF9`).
4. Still open:
   - the fast "fully healed" (`convert` excess);
   - the knife flash at punch start.
5. If it works, commit everything.
