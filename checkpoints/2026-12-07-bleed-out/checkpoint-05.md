# Checkpoint 05: "is down" was the life state, not the graph bool: IsDowned needs both

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoints 02–05)

## Test (user, 2026-12-12 08:05): checkpoint 04 failed
Logs: `logs/2026-12-12-0805/` (`Injury_Engine.log`, `Papyrus.0.log`, `MANIFEST.txt`).
- Both panel starts still refused: [Papyrus.0.log:1137](logs/2026-12-12-0805/Papyrus.0.log#L1137)
  `BeginTorture: Nia The Nerd is down` (08:05:00), [:1141](logs/2026-12-12-0805/Papyrus.0.log#L1141) `Coralyn is down`.
- The checkpoint 04 DLL was loaded (log start 08:03:17), verbose on (`Injury_Engine.log:301`, 08:04:40), but there is no
  `stale, ignored` line and no line naming either actor.

## Findings
- Checkpoint 04's diagnosis was wrong. `IsDowned` checks `g_downed`, then `actor->IsBleedingOut()`, then the graph bool,
  and the committed code (HEAD) had the same order, so the graph bool was never reached. CommonLib
  `Actor::IsBleedingOut()` (`ActorState.h:163` in the fork) is the life state `kBleedout` / `kEssentialDown`: that is
  what is true on the standing actors. They are not in `g_downed`.
- Likely source: both are Diary of Mine slaves (`DOM_SlaveManager` index 0 / 1, Papyrus.0.log:1117-1118). DOM stands
  captured slaves up with `PlayIdle(BleedOutStop)` (`DOM_Actor.psc:1475`, `Anim_BleedOutStop` :8819), an animation only.
  The life state stays bleedout and is saved with the game. This is inferred, not yet proven in a log.

## Changes
- `InjuryEngine::IsDowned` (`InjuryEngine.cpp`): `g_downed`, or the life state and graph bool `IsBleedingOut`
  **together**. A disagreement is logged (verbose, per actor every 10 s): `IsDowned <actor>: life state <n> graph
  IsBleedingOut <b>[ (unread)] health <cur>/<max>, not down` (life state 3 = kBleedout, 4 = kEssentialDown).
- Comments in `InjuryEngine.h` and `Injury_Engine_Engine.psc`; CLAUDE.md (Running tortures, `IsDowned`); KNOWLEDGEBASE
  paragraph 2 under "Papyrus IsBleedingOut misses torture bleedout" rewritten with the corrected cause.
- Also fixes, through `IsDowned`, the side effects on such slaves: `TortureSlot` ending at once as `collapsed`, and
  `HoldVictim` / `KeepCowering` not cowering them.
- Not done: resetting the stuck life state (DOM may rely on it).

## Deployed
`make dll` OK → `SKSE/Plugins/Injury_Engine.dll` 08:09:48; `make papyrus` OK → `Scripts/*.pex` 08:09:49 (the `.psc`
change is comment-only); no Injury_Engine dll / pex in overwrite.

## Not yet tested
Everything above. Open question: is the graph bool false on the standing slaves? If it is also true, the new log line
will show it and the next step is a health test.

## Next (in-game, user, verbose on)
1. Panel torture on Coralyn, then on Nia: both should start.
2. Whip one to collapse; while she is down, a panel start is refused with "... is down and can't be tortured". After
   she stands, it starts.
Agent then: snapshot the logs; grep `IsDowned` (life state / graph / health per actor), `BeginTorture`,
`downed` / `recovered`.
