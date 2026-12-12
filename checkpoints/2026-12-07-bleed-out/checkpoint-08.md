# Checkpoint 08: "Disallow weapons" button for DOM slaves (Allow verified)

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoints 02–08)

## Test (user, 2026-12-12): checkpoint 07
- The "Allow weapons" button was verified in game (reported by the user; no logs snapshotted).

## Goal
For completeness: a "Disallow weapons" button in the same place for a DOM slave that has the permission.

## Changes
- `Injury_Engine_DOM.psc`: `SetWeapons(a, allow)` (DOM's setter `mind.should_hold_weapons`); `AllowWeapons` /
  `ForbidWeapons` wrap it.
- `Injury_Engine_Actions.psc`: `DomWeapons(a)` → `allowed` / `forbidden` / "" (not a DOM slave or no DOM);
  `TortureStatus` gets it as a 7th field (`|<dom>`); global `ForbidWeapons(a)` (papyrusQuery) takes the permission back,
  refused with a notification while `a` is torturing (DOM would strip the whip / DOMSlap mid-torture), answers with
  the new status.
- Panel `injury_engine_torture.js`: `parseStatus` reads field 7 into `tUi.dom` (threaded through
  `applyTorturerStatus` and `queryTarget`'s tortured branch); `domButton()` shows "Allow weapons" (blocked / forbidden)
  or "Disallow weapons" (`allowed`, not while the torturer is torturing) beside the method pulldown;
  `weaponsButton(label, fn, tip)` is the shared click flow (was `allowButton`).
- Docs: CLAUDE.md, `docs/authors/actions.md`.

## Deployed
`make papyrus` OK 08:44:00 (`Injury_Engine_Actions.pex`, `Injury_Engine_DOM.pex`); no `DOM_*.pex`. JS edited in
place, not syntax-checked (no node). No DLL change.

## Not yet tested
Disallow button; checkpoint 06 items (healing defaults, require_whip off, passive healing speed, the cut-off report).

## Next (in-game, user)
1. Torture panel, a DOM slave with "Hold weapons" (e.g. the one allowed in checkpoint 07) as torturer: "Disallow
   weapons" beside the method pulldown; click → whip / slap greyed "(DOM slave: no weapon permission)", button turns
   into "Allow weapons"; DOM MCM shows "Hold weapons" off.
2. While that slave is torturing (method "stop" shown): no Disallow button.
3. A non-slave torturer: no button at all.
Agent then: snapshot logs; grep `Papyrus.0.log` for `ForbidWeapons`, `SetWeapons`, `TortureStatus`.
