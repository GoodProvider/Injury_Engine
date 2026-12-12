# Checkpoint 07: "Allow weapons" button for DOM slaves in the torture panel

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoints 02–07)

## Goal
User request (2026-12-12): an allow button next to whip and slap in the torture panel that changes the DOM slave's
setting, so a Diary of Mine slave without "Hold weapons" can whip / slap without opening DOM's MCM.

## Findings
- DOM's MCM "Hold weapons" toggle (`PAH Diary Of Mine/Scripts/Source/DOM_MCM.psc:4510`) sets
  `akMind.should_hold_weapons`. That setter (`DOM_Mind.psc:16703`) sets faction DOMShouldHoldWeapons **and** the cached
  `__should_hold_weapons`, then takes the weapons out of the slave's inventory bag. The faction alone is not enough:
  DOM reads the faction into the cache only at init (`DOM_Mind.psc:1105`) and `OnObjectEquipped` reads the cache.
- `DOM_API` is the DiaryOfMine.esm quest 0xD61 (as used by `SkyrimNet_DOM_API.GetSlave`), `GetDOMActor(a).mind`.

## Changes
- `Headers_Source/DOM/DOM_API.psc`, `DOM_Actor.psc`, `DOM_Mind.psc`: compile-only stubs (header dir, never shipped;
  `make release` copies `Scripts/`, not `Headers_Source/`). Header dir added to `.vscode/tasks.json`, `Makefile`
  `PAPYRUS_HEADERS`, `skyrimse.ppj`.
- New `Scripts/Source/Injury_Engine_DOM.psc`: global `AllowWeapons(Actor)` sets `mind.should_hold_weapons = true`.
  The only script with DOM types; called only after `WeaponsForbidden` checked that DiaryOfMine.esm is loaded.
- `Injury_Engine_Actions.psc`: global `AllowWeapons(Actor) -> String` (panel `papyrusQuery`): grants when
  `WeaponsForbidden`, a notification when DOM refuses, returns the new `TortureStatus`.
- Panel `injury_engine_torture.js`: while whip or slap has reason `slave`, an "Allow weapons" button sits beside the
  method pulldown (one button: one DOM permission covers both). A click queries `AllowWeapons` and applies the
  returned status, so whip / slap become selectable and the button goes away.
- Docs: CLAUDE.md (Running tortures, panel), `docs/authors/actions.md`, KNOWLEDGEBASE (DOM weapon permission section).

## Deployed
`make papyrus` OK 08:37:57 → `Scripts/*.pex` incl. new `Injury_Engine_DOM.pex`; no `DOM_*.pex` written. No
Injury_Engine pex or panel JS in overwrite. No DLL change. JS not syntax-checked (no node on this machine).

## Not yet tested
Everything above, plus checkpoint 06's Next (healing defaults, panel reasons).

## Next (in-game, user)
1. Torture panel with Nia or Coralyn as torturer: whip / slap greyed "(DOM slave: no weapon permission)" with an
   "Allow weapons" button beside the method pulldown.
2. Click it: whip / slap become selectable, the button disappears; DOM's MCM shows "Hold weapons" on for that slave
   (DOM may also equip the slave's own weapons from its bag).
3. Start a whip torture with that slave: no equip / unequip loop.
4. Checkpoint 06 items still open: dashboard regen 75 / hours 1.33, require_whip off, passive healing speed, and the
   cut-off report ("still disabled in the ...").
Agent then: snapshot logs; grep `Papyrus.0.log` for `AllowWeapons`, `Injury_Engine_DOM`, `TortureStatus`.
