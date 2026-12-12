# Checkpoint 05: the whip switch moved Sven onto Coralyn

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-14-11-11/](logs/2026-12-12-14-11-11/)

## Goal

Continued from checkpoint-04. The user's report on the 14:09 test: Sven "equipped knife, put away knife, walked up to nina and started punching. switched to whip, hit nina a few times, then ended up facing away from nina and never hit nina again".

## Findings

- **The checkpoint-04 fixes work.**
  - No song between punch and whip: `Scene: Sven is a bard, songs stay stopped (restart)` ([Papyrus.0.log:3927](logs/2026-12-12-14-11-11/Papyrus.0.log#L3927)), and no `plays again`.
  - The whip never froze. Swings 1–20+ each ended with a `HitFrame`, and lashes landed every swing.
  - The one step in arrived (`stepping in 95 -> 55`, then `stepped in to 56`, [Injury_Engine.log:896-899](logs/2026-12-12-14-11-11/Injury_Engine.log#L896)).
  - No `2 swings missed` came after whip swings.
- **The whip went to Coralyn, not Nina (panel).**
  - The menu was opened on Coralyn: `TortureStatus: Coralyn` ([Papyrus.0.log:3918](logs/2026-12-12-14-11-11/Papyrus.0.log#L3918)).
  - Then `Begin: Bob: Sven -> Coralyn whipping` ([:3935](logs/2026-12-12-14-11-11/Papyrus.0.log#L3935)).
  - Cause: the checkpoint-02 rule. When a busy torturer is picked for another menu actor, the panel keeps that actor as tortured, so picking a method restarts the torture onto it. Coralyn was low (cowering) and behind Sven, so he turned away from Nina. He kept whipping Coralyn.
- **"Hit Nina a few times" was a stale chain (race).**
  - `Finish ... reason:restart` came at 14:09:29.
  - At 14:09:30 a punch chain started on Nina (`start whip:false reach:80`, [Injury_Engine.log:769](logs/2026-12-12-14-11-11/Injury_Engine.log#L769)). That was the old slot tick, which had yielded across the `Finish` and then called `StartStrikes` with its locals.
  - The new `Begin` lent the whip, so that chain whipped Nina in swings 3–6 ([:816-857](logs/2026-12-12-14-11-11/Injury_Engine.log#L816)).
  - At 14:09:34 the new run's chain took over on Coralyn ([:858-860](logs/2026-12-12-14-11-11/Injury_Engine.log#L858)).
- **The knife at the start of a punch is still there** (cosmetic, from checkpoint-04).

## Changes (built 14:12: `Scripts/Injury_Engine_TortureSlot.pex`; panel JS edited in place; DLL unchanged; no shadow copy in overwrite)

- `PrismaUI/.../injury_engine_torture.js`:
  - A torturing torturer always gets its running victim as tortured, so a method change keeps the victim. To move the torture, pick another tortured.
  - `keepTortured` is now passed only by the DOM weapons button.
- `Injury_Engine_TortureSlot.psc`:
  - New saved `run_id`, incremented in `Begin`.
  - `Tick` captures it, and `Stale(run)` (`!active || run != run_id`) returns before the walk / strike block and before `StartStrikes`.
- Docs:
  - CLAUDE.md: the panel sentence and `run_id`;
  - `docs/authors/actions.md`;
  - CHANGELOG "Unreleased";
  - KNOWLEDGEBASE "A slot tick outlives a Finish on another thread".

## Not yet tested

- Both changes.

## Next

1. In game, at the Sleeping Giant:
   - Order Sven to punch Nina, then open the TargetMenu on someone else (Coralyn) and switch his method to whip.
   - Expect the tortured to show Nina, and after the switch only Nina is whipped.
   - Also try a switch from the menu opened on Nina herself.
2. Logs to check:
   - after `finish ... reason:restart`, no `strike chain ... start` for the old method before the new `Begin`;
   - `Begin: ... Sven -> Nina whipping`.
3. Still open: the knife flash when a punch torture starts (`ArmTorture` draws with empty hands, and the NPC auto-equips its best weapon).
4. If it works, commit everything.
