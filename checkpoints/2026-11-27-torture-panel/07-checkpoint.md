# Torture panel checkpoint 07 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–06 and
review-02 is still uncommitted in the same tree.

## Goal

Fix what the in-game test of the checkpoint 06 build showed (TargetMenu, Nia The Nerd → Coralyn, whip, slap, punch,
fire). During the session the user added two requests: an optional DirectNarration when a running torture **ends**,
and one when it **begins**.

## Findings

Logs: [logs/2026-11-28-09-49-00/](logs/2026-11-28-09-49-00/) ([MANIFEST.txt](logs/2026-11-28-09-49-00/MANIFEST.txt)).
The test ran 09:33–09:37 on the 09:28 DLL and the 06 `.pex` files.

What worked: the whip is drawn at once, the stuck teleport fires, and swings come back to back (`gap` 0.7–1.0 s,
`(next)`, [Injury_Engine.log:296–614](logs/2026-11-28-09-49-00/Injury_Engine.log)).

- **Pushed out of range:** every hit moves Coralyn back about 0.1 m. Whip 1.0 → 1.38 m, slap 0.6 → 1.39 m, punch
  0.6 → 1.49 m ([Papyrus.0.log:7475–7630, 7690–7746, 7818–7872](logs/2026-11-28-09-49-00/Papyrus.0.log)). A hit
  connects only up to about 1.2–1.27 m: `AddTarget` from caster 24005902 stops after that (Injury_Engine.log 298–610,
  659–774). The 1.5 × `LeaveReach` (2.57 m for the whip) kept Nia swinging at air.
- **Circle dance / stuck at the reach edge:** `Approach` aimed at a point in front of Coralyn, with a follow radius of
  0.4 × reach. Nia came from the side or behind, so she circled, and she stopped right at the edge: 1.01–1.04 m
  against a 1.00 m reach (Papyrus 7673–7688, 7792–7815, 7881–7884), and 3.95 m against 3.57 m for fire (8107–8112).
  Every walk ended in a teleport.
- **Fire never hit:** one `cast FE05C816 … cost:2.1/s` line (Injury_Engine.log 1444–1445), then no `AddTarget` and no
  torture tick from Nia for 20 s. `CastSpellImmediate` of the concentration spell lands nothing.
- **Punch torture ended "combat":** each punch made Coralyn start combat (13 `calm:` lines, Injury_Engine.log
  869–1347), and there was no `fight reaction` line at all. The torture finished on combat (Papyrus 7915).
- **TargetMenu defaults:** when the last torturer was the menu's actor, `onOpen` swapped in another torturer and
  relied on the async `TortureStatus` reply to correct it. Picking Nia again then cleared the tortured, and `render`
  fell back to `torturedPool[0]`, the player. `SkyrimNet_SexLab.log` has no query lines, so the reason the reply did
  not restore the pair is unknown. A verbose trace has been added.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `StrikeReach`: 80 units for whip / slap / punch, 250 for spells. New `StandOff` (0.56 × reach). `Approach` aims at a point on the line from the victim toward the torturer (`GetHeadingAngle`, follow radius 15) and is re-aimed every poll. `WalkTo` re-aims too. `TeleportNear` lands on the torturer's side. `LeaveReach` is gone. New `NarrateTorture(phase, …)`, called from `BeginTorture` (but not on a method switch). `TortureStatus` gets a verbose trace |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | While striking, a victim within 2 × reach (`DRIFT_FACTOR`) only makes the torturer step in, and the chain keeps running. New `WalkStep` (shared walk / teleport logic). `OnTortureClose` handles mod event `Injury_Engine_Close` (registered in `Begin` / `Validate`, unregistered in `Finish`). Combat ends the torture only after `COMBAT_GRACE` (2 s) in a row, and `OnCombatStateChanged` is removed. `Finish` calls `NarrateTorture("end", …)` for a stop, a collapse or the time limit |
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) / [.h](../../SKSE_Source/include/StrikeChain.h) | `Start(…, reach)`. Above reach there is no swing: `closing` is set, the close event goes out once with sender = the torturer, and swings resume `in reach`. Verbose `out of reach` with both positions. Spells: when no real tick arrives within 0.6 s (`NoteSpellTick`), a direct tick runs after the lock (`MarkQuiet`, `NoteCalm`, `OnDamage(victim, torturer, 1, source)`, dual secondary drain) and the effect shader and hit art are refreshed once a second. The cast line logs `magnitude` |
| [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp), [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp), [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) | `NoteSpellTick` in the torture-effect branch. `StartStrikes` takes a `reach` argument |
| [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc), [manifest.yaml](../../SKSE/Plugins/SkyrimNet/config/plugins/Injury_Engine/manifest.yaml) | New settings "Torture begins" / "Torture ends" (`injury_engine.narration.torture_begin_mode` / `torture_end_mode`, Direct Narration / Event / Silent) |
| `injuries/humanoid/{whipping,slapping,punching,pinching,pulling,fire,frost,shock}.json` | New keys `action.begin`, `action.end`, `action.end_collapsed` |
| [injury_engine_torture.js](../../PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js) | Nothing is defaulted before `TortureStatus` answers: the torturer shows "…". For an actor who is torturing or tortured, the pair is kept and "stop" is selected. Otherwise the menu's actor becomes the tortured (`choosePlainPair`). Picking a new torturer keeps a pair. The player is never the default tortured |
| Docs | CLAUDE.md, KNOWLEDGEBASE "Visible strikes" (10)–(13), CHANGELOG.md, CHANGELOG-player.md, `docs/developers/overlay.md`, `docs/authors/actions.md`, `injuries/guide.md` |
| Build | `make dll` → `SKSE/Plugins/Injury_Engine.dll`. `make papyrus`: 7 files, no errors. No ESP change. The JS was not syntax-checked (no Node on this machine) |

## Not yet tested (risks, each with a fallback)

1. `KeepOffsetFromActor` toward a side point may still stop short. Sign: `approaching` distance stalls above 80 units
   (1.14 m). Fallback: lower `StandOff` or the follow radius.
2. The step-in may look like a shuffle between swings, or may not trigger. Sign: `out of reach` lines with no
   `stepping in` trace, then `in reach`. Fallback: a short C++ `SetPosition` glide.
3. Direct spell ticks: check `direct tick` lines and the torture bar. The beam itself may still not show (only the
   hand pose and the victim's shader). Fallback: a fire-and-forget TargetActor spell (ESP change).
4. The begin narration plus the scene's `start` line from the first hit: the second waits for the reply gate, so they
   should not overlap. Check that the order sounds right.
5. TargetMenu: if `TortureStatus` returns null (the query fails), the panel falls back to "menu actor = tortured". The
   new verbose `TortureStatus` trace shows whether the query reaches Papyrus.
6. The `GetFactionFightReaction` site is not reached for a follower victim. This is not fixed; the 2 s combat grace
   covers it.
7. The magicka cost of 2.1/s looks low (it is logged next to the magnitude now).

## Next

1. Make sure MO2 loads this folder's DLL and `Scripts/*.pex`, with no stale copies in overwrite. Keep verbose
   logging on. Reload the SkyrimNet dashboard so the two new settings appear.
2. TargetMenu on Coralyn → Torture, Nia, **whip**, starting from behind Coralyn more than 3 m away. Expected: a begin
   narration, Nia walks straight in with no circling, and swings resume after `out of reach` / `stepping in`. Every
   swing gets an `AddTarget` from Nia.
3. **slap**, **punch** (should run past 30 s with no `finish … combat`), then **fire / frost / shock**: `direct tick`
   lines, the bar rises, the shader shows on Coralyn, and Magicka drains and recovers.
4. Open the TargetMenu on Nia and on Coralyn mid-torture: Nia → Coralyn, "stop". Switch the method: same pair, no new
   begin line. Open it on a third NPC: that NPC is the tortured.
5. Stop: an end narration plays, the gear comes back, and Nia follows. Also let a victim collapse (end_collapsed) and
   test the time limit.
6. Bring `Papyrus.0.log`, `Injury_Engine.log`, `Magelight.log` and `SkyrimNet_SexLab.log`, then resume from
   `08-checkpoint.md`.
