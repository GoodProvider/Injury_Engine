# DOM punishment reason in torture narration — handoff v01 (2026-11-30)

## Status
Built, not yet tested in game. Papyrus compiled in both repos (Injury_Engine `compile: papyrus`, SkyrimNet_DOM `compile: pyro`). No DLL / JSON / ESP change.

## Problem
Papyrus.0.log 09:45:17: Bob lashed Coralyn (DOM slave). Injury_Engine sent `SceneSend: Start ... lash ... face` in the same second that SkyrimNet_DOM's `OnInjuryTorture` opened the player's reason list. The reason (`ApplyTortureReason ... crying in front of Bob`) came at 09:45:19, as a separate event. Coralyn: "whatever I did...". The 09:45:25 start line also lacked the reason.

## Findings
- `Injury_Engine_Torture` is an async mod event, so DOM can't add to the line it reports.
- Reasons are known later: random reason in the same handler, or after the player's list pick.

## Current fix
- Injury_Engine (`Injury_Engine_Main.psc`): StorageUtil narration reason contract on the victim (`injury_engine.narration_reason`, `_by`, `_time`, `_wait`, `_expected`).
  - `ReasonFor` appends the sentence to start / switch lines (`SceneSend`, `ReasonsText`).
  - `ReasonHeld` holds start lines (`KEY_SC_HOLD`, `KEY_SC_BORN`; `SceneMatches`, `SceneTick` loop, `NarrateInjury` immediate start).
- SkyrimNet_DOM:
  - `SkyrimNet_DOM_API.psc`: helpers plus `TortureReasonSentence` (names only).
  - `ApplyTortureReason` sets the reason; `EndStalePainPunishment` clears it.
  - `SkyrimNet_DOM_Events.psc`: `expected` every 2 s per slave, `NarrationReasonNone` on decline, fresh clear / touch, and `NarrationReasonPending` (30 s) while the list is open.

## Known limits
- `again` lines carry no reason (on purpose).
- If the player leaves the list open more than 30 s, the provisional random reason goes out.
- The first torture right after a load waits until the 2 s DOM scan has set `expected`.

## Next step for the developer
1. Make sure MO2 loads `SkyrimNet_DOM` (the `+` folder) and `Injury_Engine` with no stale overwrite `.pex`.
2. Turn on verbose logging. Whip a slave with `dom.punish.torture_choose_reason` on.
   - Expect a `[v] ... start hold for narration reason:1` line.
   - After the pick, expect `SceneSend: Start ... <lash>. Bob is punishing Coralyn because Coralyn ... Bob.`
3. With the list off: the first start line has the reason (delay ≤ 1.5 s).
4. Pause more than 3 s, whip again: the new start line still has the reason.
5. Torture a non-slave: no delay, no reason.

## After it holds
Commit both repos. Mention it in the release changelogs for both mods.
