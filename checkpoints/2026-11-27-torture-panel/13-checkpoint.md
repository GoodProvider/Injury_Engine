# Torture panel checkpoint 13 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The work from checkpoints 01–12 and
review-02 is still uncommitted in the same tree. Also touched: `../SkyrimNet_SexLab` (two YAMLs + CHANGELOG, uncommitted).

## Goal

z-plan.md 9–11:
- The torture panel gets a **hits** pulldown: 3, 9, 12+ (12+ = until stopped).
- The YAML `hits` param takes `3|9|many`.
- With Injury_Engine loaded, SkyrimNet_SexLab's Whip actions are turned off.

User decisions: YAML `3|9|many` (`few` dropped from the prompt but still accepted, = setting `few_strikes`); panel 12+ =
until stopped (default); both SexLab Whip actions; detect by a new GLOB in Injury_Engine.esp.

## Findings

- Snapshot [logs/2026-11-28-18-26-40/](logs/2026-11-28-18-26-40/) ([MANIFEST.txt](logs/2026-11-28-18-26-40/MANIFEST.txt)):
  not reviewed. No log evidence was needed for this change.
- SexLab `firePapyrusOption` (`../SkyrimNet_SexLab/PrismaUI/views/SkyrimNet_SexLab/index.html` 6089) passes the
  extra params by name with the given `parameterMapping`, so a 5th dynamic `hits` reaches `TM_StartTorture`.
- The SexLab Whip actions had no `eligibilityRules` of their own (the `sexlab_punish` category's rules apply on top).
  Custom/Papyrus decorators return empty in eligibility (KNOWLEDGEBASE), so the gate is `get_global_value`.

## Results (Papyrus compiled 18:28, ESP built 18:27; not tested in game; no DLL change)

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `StrikesOfHits`: `few` → `few_strikes`; empty or containing `+` → 0; else `hits as int`, ≤0 → 0, capped at new `MAX_HITS` 50. `TM_StartTorture(..., String hits = "")` passes `StrikesOfHits(hits)` |
| YAML | `SpeakerTorturesTarget` / `TargetTorturesSpeaker`: `hits` = `3\|9\|many`, description "3 for a short punishment, 9 for a longer one (both end by themselves), many …". `TortureBegins` reworded ("a set number of strikes") |
| [injury_engine_torture.js](../../PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js) | `HITS` (3 / 9 / 12+ → `many`), `tUi.hits` default `many` (kept across opens), `hitsCascade` (`torture_hits_pulldown`), field after method (hidden on stop or while a status query is pending), `hits` in the start mapping |
| [0800_injury_engine_torture.json](../../SKSE/Plugins/SkyrimNet_SexLab/webui/TargetMenu/Actor/options/0800_injury_engine_torture.json) | `hits` dynamic param |
| ESP | New GLOB `injury_engine_installed` 0x82B = 1 ([Spriggit file](../../Spriggit/Injury_Engine/Globals/injury_engine_installed%20-%2000082B_Injury_Engine.esp.json)), `make esp` |
| SkyrimNet_SexLab | `SexLab_Punish_Whipping_Oral_Target.yaml` / `_Speaker.yaml`: rule `get_global_value injury_engine_installed != 1`. CHANGELOG 0.37.7 "Injury Engine" section |
| Docs | CLAUDE.md (Form ID 0x82B, hits, panel), docs/authors/actions.md, docs/developers/papyrus.md, README.md, manifest.yaml (`few_strikes` = legacy only), injuries/guide.md, CHANGELOG.md, CHANGELOG-player.md |

## Not yet tested (risks)

1. **Missing global without Injury_Engine:** assumed `get_global_value` of an unknown EditorID gives 0 / null so
   `!= 1` passes. If SkyrimNet fails the condition instead, SexLab's Whip actions vanish for everyone without Injury
   Engine. Must be checked before a SexLab release; add a KNOWLEDGEBASE entry (both repos) with the result.
2. `"9 strikes"` and similar parse via `as int` (leading digits); a word like `"nine"` counts as until stopped.
3. The panel's `hits` is ignored for method `stop`.
4. Risks 1–7 from checkpoint 12 are still open (few-chain timing, whip last lash, collapse line, cower re-send, unused
   DLL `strike_methods` decorators).

## Next

1. Make sure MO2 loads this folder's `Injury_Engine.esp` and `Scripts/*.pex`, and the SkyrimNet_SexLab folder's
   YAMLs, with no stale copies in overwrite. Turn verbose logging on.
2. Console: `help injury_engine_installed` shows the GLOB = 1.
3. Panel → Torture: a **hits** row shows 3 / 9 / 12+ (12+ selected). Start with 3: trace `BeginTorture … strikes:3`,
   then `reason:done`. Start with 12+: `strikes:0`, runs until Stop or a collapse.
4. Ask an NPC to give a 9-hit whipping: `SpeakerTorturesTarget` with `hits: 9` → `strikes:9`, `swings:9/9`,
   `reason:done`. Ask for an endless one → `hits: many`, `strikes:0`.
5. Check `openrouter_input.log`: with Injury_Engine on, "Whip" / "Whip (by target)" are not in the action list. Then
   disable Injury_Engine in MO2 once and check that they come back (risk 1).
6. Run checkpoint 12's open tests (few melee / whip / fire, collapse) if not done yet.
7. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `14-checkpoint.md`.
