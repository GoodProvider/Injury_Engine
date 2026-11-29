# Torture panel checkpoint 12 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The work from checkpoints 01–11 and
review-02 is still uncommitted in the same tree.

## Goal

Correct the misunderstanding in checkpoint 11. A torture activity should work like this:

- While it runs, the NPC victim **cowers**. Torture bleedout shows the bleedout animation.
- It ends on any of these:
  - a YAML stop action
  - the panel's Stop
  - the victim **collapsing** into torture bleedout
  - combat, for example from `Start_Fighting` (this is allowed)
  - death, unload, or the time limit (all kept)
- `Torture_Target` is retired. The begin actions get a new parameter `hits: few|many`:
  - **few** is what `Torture_Target` did: a short burst of strikes that ends by itself.
  - **many** runs until stopped.
- The panel always starts **many**.

## Findings

The 17:51 run was read live at about 17:52. The live logs were overwritten by an 18:01 session before this snapshot,
so the lines below are from that live read. Snapshot: [logs/2026-11-28-18-11-17/](logs/2026-11-28-18-11-17/)
([MANIFEST.txt](logs/2026-11-28-18-11-17/MANIFEST.txt)); it holds a short session with no torture.

- 17:51 run: `finish: Nia The Nerd -> Coralyn punching reason:Combat elapsed:4.37`. The cause was an LLM
  `Start_Fighting` ("Nia The Nerd attacks Coralyn", 17:51:44). A collapse was not involved. The user says this is
  fine.
- The 17:16 fire run kept torturing after `downed Coralyn … bleedout`
  ([logs/2026-11-28-17-20-10/Injury_Engine.log](logs/2026-11-28-17-20-10/Injury_Engine.log) 2990). Checkpoint 09
  had removed the collapse stop on purpose. The user now wants the collapse to end the torture.
- `StrikeChain::SwingCount` returns 0 once a chain has ended (the entry is erased). The slot has to remember the last
  count it saw.

## Results (Papyrus compiled 18:11, not tested in game; no DLL / ESP change)

| Part | Change |
|---|---|
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `StopReason` returns `collapsed` on `victim.IsBleedingOut()`. New saved props: `max_swings`, `swings_done`, `chain_swings`, `chain_seen` and `cast_time`, plus the constant `FEW_CAST_SECONDS` 1.0. `Begin(..., akMaxSwings = 0)` stores `max_swings`. **Melee few:** `StartStrikes(..., reach, max_swings - swings_done)`; `FewStrikesDone` (tracks the chain only while `holding`) finishes with `done` once the chain has been seen and is gone. `EndChain` (walk-away stop, `Validate`) adds the chain's swings to `swings_done`. **Spell few:** in-reach time adds up to `max_swings` × 1 s, then `done`. Verbose `swings:N/M` / `cast:Ts/Ts`. `Begin` trace has `strikes:` |
| [Injury_Engine_Torture.psc](../../Scripts/Source/Injury_Engine_Torture.psc) | `StartTorture(..., maxSwings = 0)` passes it through to `Begin` |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `BeginTorture(..., restart, maxSwings = 0)` refuses a downed victim (trace `<victim> is down`). New `StrikesOfHits`: `few` gives `main.few_strikes`, anything else gives 0. `SpeakerTorturesTarget` / `TargetTorturesSpeaker` take `hits`. `NarrateTorture`: `done` uses `action.end`, `collapsed` uses `action.end_collapsed`. `TortureTarget` is now a wrapper to `BeginTorture(..., few_strikes)`. `WalkTo` and `StillStriking` are removed |
| [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc) | `max_strikes` → `few_strikes` (`injury_engine.action.few_strikes`, default 3) |
| YAML | `Torture_Target.yaml` deleted. `SpeakerTorturesTarget.yaml` / `TargetTorturesSpeaker.yaml` get the `hits` param (`few\|many`) and description. `TortureBegins.yaml` and `manifest.json` reworded |
| Settings | [manifest.yaml](../../SKSE/Plugins/SkyrimNet/config/plugins/Injury_Engine/manifest.yaml): "Strikes in a short torture" (1–10, default 3) replaces "Maximum lashes per action". `whipping.json` defaults: `few_strikes: 3` |
| Injury JSON | New key `action.end_collapsed` in whipping, slapping, punching, pinching, pulling, fire, frost and shock |
| Docs | CLAUDE.md, AGENTS.md, README.md, docs/authors/actions.md (the `Torture_Target` Execution section is gone), docs/developers/papyrus.md, injuries/guide.md, KNOWLEDGEBASE.md, release-guide.md, FOMOD(_source)/ModuleConfig.xml, CHANGELOG.md, CHANGELOG-player.md |

## Not yet tested (risks)

1. **few, melee:** the chain must be seen striking at a 0.5 s tick before it ends. A 1-swing chain that ends between
   two ticks would be started again, giving one extra swing. That is unlikely, since a swing plus `attackStop` takes
   about 1 s.
2. **few after a walk-away:** the swings of a chain the glide could not hold count. A swing that never played is
   still counted, so fewer hits may land than asked for.
3. **Whip few:** the last lash comes from a `HitFrame` mod event. `Finish` unsets `in_action` up to 0.5 s later, and
   a slow queue could drop that lash.
4. **Collapse line:** a stray hit while the victim is down can still add the scene's "collapses." (`g_collapsePending`)
   after `action.end_collapsed`.
5. **SkyrimNet:** an empty or invalid `hits` value counts as many.
6. **Unused code (remove at the next DLL build):** the DLL decorators `injury_engine_strike_methods` / `_hints` and
   the comments in `StrikeChain.h` / `TortureMethods.h` that mention `Torture_Target`.
7. **Carried over from 11:** the cower re-send may pop the animation every 3 s; the Wait package may play idles over
   it.

## Next

1. Make sure MO2 loads this folder's `Scripts/*.pex` with no stale copies in overwrite, and turn verbose logging on.
   The DLL is unchanged since checkpoint 11.
2. In the SkyrimNet dashboard, check that the setting "Strikes in a short torture" shows (default 3) and that
   `Torture_Target` is gone from the actions.
3. Ask Nia to punch Coralyn a few times (`SpeakerTorturesTarget`, `hits: few`). Expected:
   - Coralyn cowers.
   - `strike chain … max swings:3`, then `done after 3 swings`.
   - `finish: … reason:done`, then the `action.end` line, then Coralyn stands up.
4. Panel → Torture (whip, runs until stopped). Expected:
   - Coralyn cowers through the hits until she collapses.
   - Then `reason:collapsed`, the `action.end_collapsed` line, Coralyn stays in the bleedout idle, and Nia's gear
     comes back.
   - Starting again while Coralyn is down is refused ("can't start the torture", trace `BeginTorture: Coralyn is
     down`).
5. Fire with `hits: few`: about 3 s of casting, then `reason:done`. Then `SpeakerStopsTorturingTarget` during a many
   torture: `reason:stopped by …`.
6. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `13-checkpoint.md`.
