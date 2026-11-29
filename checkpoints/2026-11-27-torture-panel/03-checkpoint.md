# Torture panel checkpoint 03 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Checkpoints 01 and 02 and the review-02
work are still uncommitted in the same tree.

## Goal

Get a running torture to its first strike. In-game test of checkpoint 02: TargetMenu → Torture, torturer Nia The Nerd
(a follower), victim Coralyn (a Diary of Mine slave), whip. Nia was lent the whip and equipped it, then put it away
and went back to sandbox idle. She never struck.

## Findings

Logs: [logs/2026-11-28-08-25-03/](logs/2026-11-28-08-25-03/) ([MANIFEST.txt](logs/2026-11-28-08-25-03/MANIFEST.txt)).

- [Papyrus.0.log:1138-1140](logs/2026-11-28-08-25-03/Papyrus.0.log): at 08:20:48 the log shows `BeginTorture`, then
  `ArmTorture: Nia The Nerd is lent Torture Padded Whip`, then `Begin ... slot alias 0`. After that there is **no**
  slot trace at all: no `[v] ... code:`, no `could not reach` and no `Finish`. Verbose logging was on, and the log
  runs on to 08:21:01.
- [Injury_Engine.log](logs/2026-11-28-08-25-03/Injury_Engine.log) ends with the `torture_order` event. There is no
  lash and no classify line.
- **Cause (~90%):** the first `Tick` found Coralyn beyond whip reach (120 units) and lifted the hold override.
  `EvaluatePackage` then gave Nia her follower package back, so she sheathed the whip and sandboxed. The latent
  `PathToReference` neither moved her nor returned. That blocked `Tick` forever: `ticking` stayed True, so every later
  update returned at once. This was the only path in `Tick` that writes no trace.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | New `Approach` (`KeepOffsetFromActor(victim, 0, reach*0.6, 0, 0, 0, 180, reach*3, reach*0.4)`, non-latent), `StopApproach` (`ClearKeepOffsetFromActor`), and `WalkTo` (Approach + a 0.25 s poll, timeout, verbose trace). In `TortureTarget`, `WalkTo(..., 10.0)` replaces `PathToReference` |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | New hidden property `holding`. `Tick` writes a verbose `tick ... distance holding` trace. When the torturer is **far**, it lifts the hold, calls `Approach`, traces `approaching` and returns. When **near**, it calls `StopApproach`, adds the hold if missing, then strikes. `Begin` no longer adds the hold up front. `Finish` clears the offset. `Validate` re-adds the hold and sets `holding` (the offset is not saved) |
| Docs | CLAUDE.md (running tortures), `docs/authors/actions.md`, the KNOWLEDGEBASE running-tortures entry (new quirk: no latent `PathToReference` in the tick), CHANGELOG.md, CHANGELOG-player.md |
| Build | `make papyrus` (the `compile: papyrus` command) compiled 7 files with no errors. No DLL or ESP change |

## Not yet tested (risks, each with a fallback)

1. `KeepOffsetFromActor` moving a follower whose follow package is running. Fallback: a Spriggit Travel / Follow
   package to a linked ref (needs an ESP change and a DLL native to set the linked ref), applied via `ActorUtil`
   while the torturer is far.
2. The sign of the offset (Y in front of the victim). `StrikeOnce` turns the torturer toward the victim anyway.
3. The lent whip coming back at the first strike (`EnsureArmed` + `DrawWeapon`) after the follower package put it
   away.
4. A save made during this test may hold the old blocked `PathToReference` stack. `Validate` resets `ticking`, so the
   torture should resume. If it stays stuck, press Stop and start it again.
5. Every checkpoint-02 risk still stands: the real hits from `attackStart` (slap / punch), `BeginCastRight` (spells),
   the DOMSlap lend, and save / load mid-torture.

## Next

1. Launch Skyrim with verbose logging on. The new `.pex` files are in `Scripts/`.
2. TargetMenu on Coralyn → **Torture**, torturer Nia, method **whip**, Start, with Nia several metres away.
   Expected in `Papyrus.0.log`: `tick ... holding:False`, then `approaching`, then `holding:True`, then
   `[v] ... code:` every 2 s. In game, Nia walks over, re-draws the whip and swings.
3. Press Stop. Nia should sheathe, the whip is taken back, her own weapon returns, and she follows again.
4. Repeat with Nia already standing next to Coralyn, then with **punch** and **fire**.
5. Run `Torture_Target` through SkyrimNet on a target far away: expect a `WalkTo ... there:True` trace, then strikes.
6. Bring `Papyrus.0.log`, `Injury_Engine.log` and `Magelight.log`, then resume from `04-checkpoint.md`.
