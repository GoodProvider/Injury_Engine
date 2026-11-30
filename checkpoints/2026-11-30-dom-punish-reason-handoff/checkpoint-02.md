# DOM punishment reason in torture narration — handoff 02 (2026-11-30)

Repos: Injury_Engine (main, baseline 0cccfc3, uncommitted) + SkyrimNet_DOM (uncommitted). Supersedes checkpoint-01.

## Status
Fix built, not yet tested in game. Papyrus compiled in both repos (Injury_Engine `compile: papyrus`, SkyrimNet_DOM `compile: pyro`). No DLL / JSON / ESP change.

## Problem (test run 09:57)
The player picked "crying" from DOM's reason list. The start DirectNarration had already gone out with DOM's provisional random reason ("unauthorized orgasm").
Log: [logs/2026-11-30-10-07-17/Papyrus.0.log](logs/2026-11-30-10-07-17/Papyrus.0.log)
- 1154: the start is held (OK).
- 1155: `SceneTick ... start hold for narration reason:0`. The hold was released before the list opened (1159).
- 1162–1164: `SceneSend` / DirectNarration went out with the orgasm reason.
- 1180: `ApplyTortureReason ... crying` arrived 2 s later. The 09:58:14 start (1236) correctly says crying.

## Cause
Two holes:
1. `SkyrimNet_DOM_API.NarrationReasonPending` called `SetNarrationReason`, which writes the text and stamp and unsets `_wait`. Only then did it set `_wait`. A SceneTick that reads in between sees a fresh reason for this torturer with no wait, and `ReasonHeld` treats that as decided.
2. `Injury_Engine_Main.ReasonHeld` tested `wait - now <= REASON_WAIT_MAX` (30). `now` is the tick's stamp, taken before the loop yields. DOM's deadline is its own clock + 30, so it can read as more than 30 ahead.

## Fix
- DOM `NarrationReasonPending` now writes `_wait` first, then `_by`, the text and `_time`. It never unsets the wait.
- Injury_Engine `ReasonHeld` reads `Utility.GetCurrentRealTime()` itself for the wait test, with 1 s slack (`REASON_WAIT_MAX + 1.0`). The comment on the keys is updated.
- Docs:
  - `docs/developers/papyrus.md` (inbound narration reason row): write the wait first.
  - KNOWLEDGEBASE.md: new entry on StorageUtil writes from two threads.

## Known limits (unchanged)
- Esc on the list, or an empty custom box, fires no callback. The start line then waits the full 30 s and goes out with the provisional reason.
- `again` lines carry no reason.
- The first torture right after a load waits for the 2 s DOM scan.

## Next (developer)
1. Make sure MO2 loads both folders and that overwrite has no stale `Injury_Engine_Main.pex` or `SkyrimNet_DOM_API.pex`.
2. Turn on verbose logging and `dom.punish.torture_choose_reason`. Whip a slave and pick a reason.
   - Expect no `start hold ... :0` before `ApplyTortureReason`.
   - Then `SceneSend: Start ... because <picked reason>`.
3. Esc on the list: the start line comes about 30 s later with the provisional reason (known limit).
4. List off: the start line has the random reason, with a delay of 1.5 s or less.
5. Torture a non-slave: no delay and no reason.
6. If it holds: commit both repos and add it to both changelogs.
