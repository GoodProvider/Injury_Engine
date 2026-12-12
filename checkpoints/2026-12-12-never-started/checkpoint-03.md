# Checkpoint 03: the bard quest restarted Sven's songs; stop it with StopAllSongs

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-13-49-18/](logs/2026-12-12-13-49-18/)

## Goal

Continued from checkpoint-02. The user's report on the 13:48 test: Sven (ordered to punch Nia) "kept equipping his knife, then putting the knife away, then taking the punching stance, looping".

## Findings

- **Stopping scenes works, but a new one starts each time.** `StopScenes` stopped a different bard scene every 2–3 s: Lute `001069C2`, Flute `00106007`, DrinkingSong02 `000D0843`, DrinkingSong03 `000D0844`, Drum `00107511`, and more ([Papyrus.0.log:3770](logs/2026-12-12-13-49-18/Papyrus.0.log#L3770), [:3809](logs/2026-12-12-13-49-18/Papyrus.0.log#L3809), [:3864](logs/2026-12-12-13-49-18/Papyrus.0.log#L3864), [:4134](logs/2026-12-12-13-49-18/Papyrus.0.log#L4134)). The slot ticks show his package alternating between the bard's `000FB904` and our hold `FE05C827`.
- **That explains the loop.** On each flip the DLL log shows `weaponSheathe`, then the chain's `draw`, then `WeapEquip_Out` twice ([Injury_Engine.log:338-342](logs/2026-12-12-13-49-18/Injury_Engine.log#L338), [:392-402](logs/2026-12-12-13-49-18/Injury_Engine.log#L392)). A draw with empty hands auto-equips the NPC's best weapon (his knife), and the slot's `EnsureArmed` unequips it for punching.
- **Punches still landed** in between (swings counted up to 39), so the hit path itself is fine.
- **Root cause in vanilla `BardSongsScript`.** Every bard scene's end fragment (`SF_BardSongs*`) calls `PlaySong(Bard, ChangeSettings = False)`, which starts the next song unless `StopSong` is True. Only `StopAllSongs()` sets `StopSong`, and vanilla's "stop playing" dialogue `TIF__0005585A` uses it.

## Changes (built 13:53: `Scripts/Injury_Engine_TortureSlot.pex`; DLL unchanged; no shadow copy in overwrite)

- `Injury_Engine_TortureSlot.psc`:
  - New globals `BardQuest()` (`Quest.GetQuest("BardSongs") as BardSongsScript`), `IsBard` (the actor is in one of the `BardSongs_Bard` / `BardSongsInstrumental_Bard` / `…_Bard2` aliases) and `IsAliasRef`.
  - `StopScene` calls `StopAllSongs()` for a bard, with the trace `scene: <name> is a bard, bard songs stopped` once per torture. It runs on every tick, in case a `PlaySong` in flight resets `StopSong`.
  - New saved property `stopped_bard` (reset in `Begin`, kept over a load).
  - `Finish` → new `ResumeBard()`: `PlaySongRequest(bard)` when the bard is still in the alias, alive and loaded, with the trace `scene: <name> plays again`.
- Docs:
  - KNOWLEDGEBASE "A scene's package beats ActorUtil package overrides" (bard paragraph added);
  - CLAUDE.md flow (`StopScenes`);
  - CHANGELOG "Unreleased".

## Not yet tested

- Sven torturing while the bard songs play: do the songs stay stopped, is there no knife, no sheathing, and do lashes / punches land?
- Sven playing again after the torture ends.
- Still open from checkpoint-02: the panel's "stop" default and a switch from "stop" to a method.

## Next

1. In game, at the Sleeping Giant while Sven plays:
   - Order him to punch Nia, then to whip her.
   - Expect: he stops playing for good, keeps his fists up (or the whip out), never shows the knife, and every swing hits.
   - Stop the torture, and he goes back to playing.
2. Next session: copy the logs before restarting the game. Look for:
   - `scene: Sven is a bard, bard songs stopped`, then no further `Scene: Sven … stopped` lines;
   - the package staying `FE05C827`;
   - no `weaponSheathe` between swings in `Injury_Engine.log`;
   - `scene: Sven plays again` at the end.
3. If it works, commit everything (give-up timer, KeepHold, scene stop, bard stop, panel default).
