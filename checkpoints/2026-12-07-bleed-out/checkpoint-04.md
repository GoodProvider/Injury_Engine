# Checkpoint 04: panel refused standing victims ("is down"): IsDowned no longer trusts the graph bool

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoints 02–04)

## Test (user, 2026-12-12 07:54–07:58)
Logs: `logs/2026-12-12-0758/` (`Injury_Engine.log`, `Papyrus.0.log`).
- Nia whipped to collapse; the time she took to stand up was acceptable (regen_rate 100 works).
- Every torture panel start failed: `BeginTorture: Coralyn is down` ×3 (07:57:05 / :24 / :44),
  `BeginTorture: Nia The Nerd is down` 07:57:57.
- The DLL never downed Coralyn (no Coralyn line in `Injury_Engine.log`), and Nia was `recovered at 24.6/163.0` at
  07:57:09, so neither was in `g_downed`. Neither was at 0 health (no vanilla bleedout), so the only check that could
  return true was `IsDowned`'s fallback, graph bool `IsBleedingOut`, which stayed true on standing actors.

## Changes
- `InjuryEngine::IsDowned` = `g_downed` or life state only. The graph bool is no longer a down test. Verbose log
  once per actor every 10 s: `IsDowned <actor>: graph IsBleedingOut stale, ignored`. The `SendBleedout` hold recheck
  still reads the graph bool.
- `Actions.TM_StartTorture`: the refusal notification for a downed victim now reads "<victim> is down and can't be
  tortured" (otherwise the old "<torturer> can't start the torture").
- Comments in `InjuryEngine.h` and `Injury_Engine_Engine.psc`; CLAUDE.md (Running tortures, `IsDowned`); new
  KNOWLEDGEBASE paragraph under "Papyrus IsBleedingOut misses torture bleedout".

## Deployed
`make dll` OK → `SKSE/Plugins/Injury_Engine.dll` 2026-12-12 08:02:27; `make papyrus` OK →
`Scripts/Injury_Engine_Actions.pex` / `Injury_Engine_Engine.pex` 08:02:27; nothing in overwrite shadows them.

## Next (in-game, user, verbose on)
1. Panel torture on Coralyn: it should start.
2. Whip Nia to collapse, let her stand, then start from the panel again: it should start.
3. Start from the panel while she is still down: refused with "Nia ... is down and can't be tortured".
Agent then: snapshot the logs; grep `stale, ignored` (confirms the cause), `BeginTorture`, `downed` / `recovered`.
