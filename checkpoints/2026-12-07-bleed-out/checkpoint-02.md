# Checkpoint 02: torture bleedout "infinite" report, code verification

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (+ uncommitted diagnostic in `SKSE_Source/src/InjuryEngine.cpp`)

## Goal
Verify libertyvalens's report (checkpoint-01): a Director torture start does nothing; the target is in bleedout; it
gets up with SkyrimNet disabled and goes down again with SkyrimNet back ("infinite bleedout"); setting
`injury_engine.body.torture_bleedout` on.

## Findings (code only, no logs yet)
1. **"Nothing happens" = silent refusal.** `Actions.BeginTorture` refuses a downed victim
   ([Injury_Engine_Actions.psc:738](../../Scripts/Source/Injury_Engine_Actions.psc#L738)); only a Papyrus `Trace`
   (`BeginTorture: <name> is down`), no notification or event on the YAML / Director path. `IsDowned` is true for our
   torture bleedout, the game's own bleedout, or graph bool `IsBleedingOut`.
2. **Up without SkyrimNet, down again with it: expected.** `g_downed` is not saved, the torture points are (co-save).
   Only `SyncHealth` → `UpdateBleedout` puts an actor down, and that runs from Main's sync loop, which needs SkyrimNet
   (Main calls `SkyrimNetApi`). Back with SkyrimNet, the first sync sees torture + health ≤ 15% and sends
   `BleedOutStart`; the 1 s recheck re-downs it whenever the AI stands it up.
3. **"Infinite" = a long hold with an exit.** Release needs health > 15% of max, or no torture left. Health is held
   at `WoundedLevel = max − torture deficit × ratio − real points × 1%`, floor 10% while torture exists
   (`WoundedLevel`, InjuryEngine.cpp ~line 681). Real points count toward the hold. What helps recovery:
   - game time: 1 torture point per tortured part per game hour (`hours_per_point`);
   - natural regen: only 10% kept while torture exists (`regen_rate`, `ConvertHealth`);
   - healing magic / potions / food: full value.
   Real points never heal by game time. So a victim with real wounds from an earlier fight and a little torture can
   stay below 15% on real points alone until the last torture point drains (a full part: 20 game hours, about 1 real
   hour at timescale 20). Unknown: does health regen run at all during the graph-only bleedout?

## Changes
- `UpdateBleedout`: verbose-only line every 10 s while an actor is held down:
  `downed <actor> held: health h/max line:L wounded:W torture:T real:R` (map `g_downedLog`, erased in
  `ReleaseDowned`). No behavior change. `make dll` OK, `SKSE/Plugins/Injury_Engine.dll` 2026-12-07 09:22:46; no
  shadowing DLL in overwrite.

## Not yet tested
Everything above is from reading code; no in-game run yet. No logs in this folder.

## Next
1. In-game test (user), verbose logging on, torture bleedout on, default timescale:
   - **A, torture only:** whip an unhurt NPC until it collapses, stop, wait ~5 real minutes, then Wait 2 h.
   - **B, fight then torture:** hurt the NPC in a short real fight to about 40%, end the fight, torture it until it
     collapses, same waits.
   - In both: try a Director / panel torture start while it is down, then cast Healing Hands on it.
2. Agent: snapshot `Injury_Engine.log` + `Papyrus.0.log` into `logs/<timestamp>/`, read `downed ... bleedout`,
   `held:` lines (does health rise, does `real` stay), `convert ...` (any regen excess while down?),
   `stood up, back into bleedout`, `recovered`, the `is down` trace. Record recovery time for A and B.
3. Decide a fix from the numbers: a notification / short event when a start is refused for a downed victim; count
   only torture toward the collapse line, or a maximum downed time; maybe full-speed regen while down. KNOWLEDGEBASE
   entry for what the logs prove.
