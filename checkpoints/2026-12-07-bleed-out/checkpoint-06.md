# Checkpoint 06: torture starts on DOM slaves; healing defaults 25% slower; panel names why whip / slap are greyed out

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoints 02–06)

## Test (user, 2026-12-12 ~08:12–08:16): checkpoint 05 passed
Logs: `logs/2026-12-12-0816/` (`Injury_Engine.log`, `Papyrus.0.log`, `MANIFEST.txt`).
- The torture now starts with both actors (Coralyn, Nia): `IsDowned` no longer reports the standing DOM slaves as down.
- Healing was too fast. The user set regen_rate 10 → 100 ([Papyrus.0.log:2693](logs/2026-12-12-0816/Papyrus.0.log#L2693),
  08:14:40), and Nia's whip wounds were fully healed by 08:16:33
  ([:3364](logs/2026-12-12-0816/Papyrus.0.log#L3364), `NarrateSourceHeal kind:2`).
- Whip and slap were greyed out for both: `TortureStatus: Nia The Nerd -> !whip,!slap,punch,Fire,Frost,Shock`
  ([:1232](logs/2026-12-12-0816/Papyrus.0.log#L1232)) and Coralyn also `!Fire,!Frost,!Shock` (no spells).
- The user turned on "NPC must already carry a whip" (require_whip TRUE,
  [:2686](logs/2026-12-12-0816/Papyrus.0.log#L2686)) thinking it enabled whips. It makes the whip stricter.
- The user's report was cut off ("it was still disabled in the ...").

## Findings
- Whip / slap greyed out = `Actions.WeaponsForbidden`: both are Diary of Mine slaves without DOM's "Hold weapons"
  permission (FACT DOMShouldHoldWeapons). This is intended: DOM's `OnObjectEquipped` (`DOM_Actor.psc:4997`) re-equips
  per `mind.should_hold_weapons` and strips the weapon. DOM only exempts punishment weapons while its own `is_training`
  behaviour runs. The panel label was wrong, though: "needs a padded whip" / "needs Diary of Mine".

## Decisions (user)
- DOM slaves: keep the block and explain it in the panel. The user grants "Hold weapons" in DOM when wanted.
- Healing: change the defaults only (25% slower): regen_rate 100 → 75, hours_per_point 1.0 → 1.33. A saved
  dashboard value stays as it is.

## Changes
- Defaults: `injuries/humanoid/whipping.json`, `manifest.yaml` (defaultValue + regen description),
  `Injury_Engine_Main.psc` (properties + `DefaultNumber` fallbacks), `InjuryEngine.cpp` (`g_hoursPerPoint`,
  `g_regenRate`), README table, KNOWLEDGEBASE (regen default note).
- `Actions.MethodsFor` / `MethodFlag`: a disabled method is `!<method>:<reason>`, with reason `slave` (WeaponsForbidden),
  `whip` (require_whip, no whip), `dom` (no DiaryOfMine.esm), `spell`.
- Panel `injury_engine_torture.js`: `parseStatus` splits off the reason (`tUi.reasons` Map, threaded through
  `applyTorturerStatus`), and `methodLabel` shows `REASONS[reason]` ("DOM slave: no weapon permission"), else `NEEDS[m]`.
  With no reason (an older .pex) the old text is shown.
- Docs: CLAUDE.md (Running tortures, TortureStatus), `docs/authors/actions.md`.

## Deployed
`make dll` OK → `SKSE/Plugins/Injury_Engine.dll` 08:28:55; `make papyrus` OK → `Scripts/*.pex` 08:28:56; the JSON /
YAML / JS are edited in place. No Injury_Engine dll / pex in overwrite. The JS was not syntax-checked (no node on this
machine).

## Not yet tested
Everything in Changes.

## Next (in-game, user)
1. Dashboard: turn "NPC must already carry a whip" back off. Set "Natural regen vs. torture wounds" to 75 and "Game
   hours per heal point" to 1.33 (the saved values override the new defaults).
2. Torture panel, Nia or Coralyn as torturer: whip and slap show "(DOM slave: no weapon permission)"; punch works.
3. Optional: give one slave DOM "Hold weapons": whip and slap become selectable.
4. Whip someone and let it heal passively: it should take noticeably longer than ~4 minutes.
5. Finish the cut-off report ("still disabled in the ...").
Agent then: snapshot the logs; grep `TortureStatus`, `ApplyPluginConfig`, `NarrateSourceHeal`.
