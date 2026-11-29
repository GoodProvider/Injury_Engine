# Torture panel checkpoint 06 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–05 and
review-02 is still uncommitted in the same tree.

## Goal

A running torture you can watch. In-game test of the checkpoint 05 build (TargetMenu → Torture, Nia The Nerd →
Coralyn, whip, slap, punch, fire, frost). The user reported:

- Nia got the whip but should draw it at once and keep it out until the torture is over.
- Nia got stuck pathfinding to Coralyn. Like SexLab, she should teleport to the victim when stuck.
- Strikes were not continuous: hit, wait a bit, hit again.
- None of the spells worked. They are concentration spells: cast until magicka runs out, wait until it is back to
  50%, repeat.

During plan review the user asked for the strike loop to move into SKSE and for best practice on stuck NPCs.

## Findings

Logs: [logs/2026-11-28-09-25-52/](logs/2026-11-28-09-25-52/) ([MANIFEST.txt](logs/2026-11-28-09-25-52/MANIFEST.txt)).
The `.pex` files were from 09:03 and the test ran 09:10–09:13, so the checkpoint 05 build was loaded.

- **Stuck:** in the first run, `approaching … distance` stayed at 3.70–3.75 m from 09:10:19 to 09:10:33
  ([Papyrus.0.log:1435–1456](logs/2026-11-28-09-25-52/Papyrus.0.log)), until the user stopped it (line 1457).
- **Weapon away on the walk:** `ArmTorture` equipped without drawing (by the 05 design), and the hold package
  (`WeaponDrawn`) was lifted while she walked. The follower package kept the whip sheathed.
- **Rhythm:** whip strikes took 1.1–2.3 s each, and the ticks were 1.5–3 s apart (lines 1584–1634). `attackStop`
  always arrived. `HitFrame` timed out only right after the draw (line 1551). The gap came from Papyrus work between
  swings. Slap and punch were the same (lines 1686–1789). Checkpoint 05 risks 1 and 2 are answered: the events
  reach the script, and an `attackStart` sent 0.1 s after `attackStop` is taken.
- **Spells:** the fire run (lines 1946–1968) and the frost run (lines 2004–2006) "struck" every ~1.8 s inside reach.
  But [Injury_Engine.log](logs/2026-11-28-09-25-52/Injury_Engine.log) has no `classify … fire` / `frost` line and no
  torture tick after 09:12:38 (line ~794 on). `BeginCastRight` never fires an NPC's spell.
- **Stuck-NPC practice:** SexLab walks with a timeout, then `MoveTo`. OStim teleports at once. Follower frameworks
  judge "stuck" by lack of progress, then `MoveTo` with an offset.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) / [.h](../../SKSE_Source/include/StrikeChain.h) (new) | Strike chain per torturer. A `BSAnimationGraphEvent` sink sends `attackStart` (facing the victim) on each `attackStop`. The whip's `HitFrame` queues a lash and sends mod event `Injury_Engine_Lash`. A 100 ms worker thread posts one task that drops dead or unloaded chains, re-swings after 2 s with no swing (drawing first, then a 1 s wait), and steps spells: `BeginCastRight` pose, then `CastSpellImmediate` from the right-hand caster every 0.25 s. Magicka is drained at `CalculateMagickaCost`/s. When she can't pay, the cast stops (`InterruptCast`) and resumes at 50% of max Magicka. Nothing drains while the game is paused. Verbose `strike chain …` lines |
| [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp), [plugin.cpp](../../SKSE_Source/src/plugin.cpp), [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) | Natives `StartStrikes(attacker, victim, whip, spell)`, `StopStrikes`, `IsStriking`, `SwingCount`, `TakeLashes`. `StrikeChain::Init` at kDataLoaded, `Reset` at kPreLoadGame / kNewGame |
| [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc) | `OnLashQueue` (mod event `Injury_Engine_Lash`) drains `TakeLashes` and calls `Lash` while `in_action` is set |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | The hold package goes on at `Begin` and stays on until `Finish`. `Tick` is a supervisor every 0.5 s (`CHAIN_POLL`). Out of reach it redraws, approaches, and teleports when stuck (`approach_start` / `approach_best` / `approach_since`). In reach it runs `EnsureArmed` + `StartStrikes`, with verbose `swings:`. `Finish` calls `StopStrikes`. `Validate` resets the walk. `STRIKE_GAP` and the `StrikeOnce` call are gone |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `ArmTorture` draws at once. New `TeleportNear` (`MoveTo` in front of the victim, facing it, never the player, logged `teleported … (why, m)`) and `TooFarToWalk`. New constants: `STUCK_SECONDS` 3, `STUCK_PROGRESS` 20 units, `APPROACH_MAX` 10 s, `TELEPORT_FAR` 1400 units (20 m). `WalkTo` (Torture_Target) teleports by the same rule. The `StrikeOnce` spell branch is removed (returns -1) |
| Docs | CLAUDE.md (running tortures), `docs/authors/actions.md`, `docs/developers/overlay.md` (Strike chain section), CHANGELOG.md, CHANGELOG-player.md, KNOWLEDGEBASE "Visible strikes" (7)–(9) |
| Build | `make dll` → `SKSE/Plugins/Injury_Engine.dll` (09:28). `make papyrus`: 7 files, no errors. No ESP change |

One change from the plan: the spell is cast from the **right-hand** caster, with the instant caster as a fallback,
so the beam comes from the hand.

## Not yet tested (risks, each with a fallback)

1. `KeepOffsetFromActor` may not move the torturer while the Wait hold package is on. Sign: every walk ends in a
   `teleported (stuck …)` line with `best:` never shrinking. Fallback: lift the hold while walking as before, and
   keep the redraw on every poll.
2. The graph sink may not get NPC events, or may get them late. Sign: `swing … (stall)` every 2 s in
   `Injury_Engine.log` instead of `(next)`. Fallback: shorter stall, or swing on a timer close to the animation
   length.
3. The repeated `CastSpellImmediate` may show no continuous beam, or land no ticks. Check for `classify … fire` lines.
   Fallback A: the instant caster. Fallback B: a UseMagic package with a linked-ref target (ESP + native).
4. The `BeginCastRight` pose may not end on `InterruptCast` (the arm stays raised). Fallback: send `CastStop` /
   `MRh_Equipped_Event`, or skip the pose.
5. `CalculateMagickaCost` might not be the per-second cost for concentration spells. Check the `cost:` value in the
   `cast` line (Flames ≈ 14/s for an unperked NPC).
6. A teleport from far away puts the torturer on the victim's facing side. If that spot is inside a wall, she may
   clip. `MoveTo` usually resolves it.
7. All the checkpoint 03 risks for slap / punch and for save / load mid-torture still stand.

## Next

1. Make sure MO2 loads this folder's `SKSE/Plugins/Injury_Engine.dll` (09:28) and `Scripts/*.pex`, with no stale
   copy in overwrite. Keep verbose logging on.
2. TargetMenu on Coralyn → **Torture**, torturer Nia, **whip**, Start, from more than 2 m away. Expected: the whip is
   out at once and stays out on the walk. If she stalls for 3 s, `TeleportNear … teleported` appears in the Papyrus
   log and she stands in front of Coralyn. Then swings come back to back (`strike chain: swing N … gap:` about one
   animation long, `(next)` not `(stall)`), with one `Lash` per swing and no sheathing.
3. Repeat with **slap** and **punch**.
4. **fire**, **frost**, **shock**: you should see a beam and `classify … fire` lines, and Coralyn's torture rises.
   Nia's magicka drains, then `cast stopped (out of magicka)`, then a new `cast` once she is back at 50%.
5. **Stop**: no lash after `finish`, `strike chain … stop after N swings`, she sheathes, the gear comes back, and she
   follows again. Also save and load mid-torture: the chain restarts.
6. Run `Torture_Target` through SkyrimNet. Counted strikes should still work, and a stuck walk should teleport.
7. Bring `Papyrus.0.log`, `Injury_Engine.log` and `Magelight.log`, then resume from `07-checkpoint.md`.
