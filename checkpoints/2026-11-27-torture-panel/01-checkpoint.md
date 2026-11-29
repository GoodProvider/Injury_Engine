# Torture panel checkpoint 01 (2026-11-27)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The working tree also holds the uncommitted review-02 work (Hooks.cpp order probe, its DLL, KNOWLEDGEBASE entry, `checkpoints/2026-11-26-review/02-checkpoint.md`). Commit that separately.

## Goal

A hotkey way to test NPC-on-NPC torture:
- A **Torture** option in SkyrimNet_SexLab's TargetMenu opens a panel with Start and four pulldowns: initiator (player included), torturer, method and tortured.
- The torture runs until stopped.
- LLM YAML categories cover both directions, with faction gates.
- Torturers that know Flames, Frostbite or Sparks get fire, frost and shock.

## Decisions

- **No SkyrimNet_SexLab code change.** Injury_Engine ships a SexLab extension panel (the same pattern as SkyrimNet_Leashed): option `SKSE/Plugins/SkyrimNet_SexLab/webui/TargetMenu/Actor/options/0800_injury_engine_torture.json` and script `PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js`.
- **No DLL change.** Strikes reuse `Main.Lash` / `Main.Torture`. The torture spells go through the existing hooks.
- **Packages are `ActorUtil` overrides, not alias packages.** SexLab's KB says `PathToReference` must run before a hold override, so the slot lifts the hold around the walk. This also kept the hand-written alias JSON minimal.
- **YAML (user decision): two categories, both directions.**
  - `TortureBegins`: `SpeakerTorturesTarget`, `TargetTorturesSpeaker`. Gate: not in combat and in neither faction.
  - `TortureStops`: `SpeakerStopsTorturingTarget`, `TargetStopsTorturingSpeaker`. Gate: in TorturerFaction OR TorturedFaction.
  - The speaker is always the initiator.
- **It ends on** stop, death, combat, victim bleedout (collapse), torturer unload, or `injury_engine.action.torture_max_seconds` (default 180 real seconds, 0 = none).
- `action.order` was already a sort number in the injury files, so the new text keys are `action.command` / `action.stop_command`.

## Results (built, not tested in game)

| Part | Files |
|---|---|
| ESP | `Spriggit/Injury_Engine/`: QUST `Injury_Engine_Torture` 0x826 (Torturer0..4, optional, script `Injury_Engine_TortureSlot`), PACK 0x827 Hold / 0x828 Still (copies of SexLab's DoNothing Wait), FACT 0x829 / 0x82A. `make esp` succeeded. A round trip through `convert-from-plugin` matched; the canonical output was copied back. `Injury_Engine.esp` rebuilt |
| Papyrus | New [Injury_Engine_Torture.psc](../../Scripts/Source/Injury_Engine_Torture.psc) and [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc). [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc): `BeginTorture` / `EndTorture`, the 4 YAML functions, `TM_StartTorture` / `TM_StopTorture`, `TortureStatus` global, `MethodsFor`, `CanUseSource`; `Setup` calls `Torture.Validate`; `TortureTarget` and `ReturnLentWhips` skip actors in a torture. [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc): `torture_max_seconds`. `compile: papyrus` command: no errors |
| YAML | `actions/TortureBegins.yaml`, `SpeakerTorturesTarget.yaml`, `TargetTorturesSpeaker.yaml`, `TortureStops.yaml`, `SpeakerStopsTorturingTarget.yaml`, `TargetStopsTorturingSpeaker.yaml` (parse OK) |
| JSON | `action.command` / `action.stop_command` in the 8 humanoid torture files; `whipping.json` `defaults.torture_max_seconds` |
| Settings | `manifest.yaml` "Torture time limit (seconds)" |
| Panel | Option JSON plus `injury_engine_torture.js`. **Not syntax-checked** (no node on this machine) |
| Release / docs | `Makefile` copies `PrismaUI`. Updated CLAUDE.md (Form IDs, Flow), README, `docs/authors/actions.md`, `docs/developers/papyrus.md`, CHANGELOG.md and CHANGELOG-player.md (Unreleased), KNOWLEDGEBASE (unverified points) |

No logs: [logs/](logs/) is empty, because this was a design and build session.

## Not yet tested (risks, each with a fallback)

1. The panel script loads and renders. Check `Magelight.log` and the PrismaUI console for JS errors.
2. `PathToReference` with the hold override lifted. Fallback: drop the hold package for the torturer.
3. `Spell.Cast` on the concentration torture spells lands torture ticks (`classify ... fire` lines). Fallback: `Main.Torture(t, v, "fire")`.
4. SkyrimNet `is_in_faction` resolves the ESL faction EditorIDs. Fallback: a global, or a `get_faction_rank` check.
5. A whip swing (`attackStart`) must not start combat. If it does, the slot ends with `reason:combat`.
6. Save and load mid-torture: the slot resumes, and the lent whip is not taken back.
7. Plus checkpoint 02 of the review: the order probe, the Torture_Target cap, a real fight.

## Next

1. Start Skyrim with SkyrimNet_SexLab enabled. Load a save with two NPCs nearby and turn on verbose logging.
2. Press the SexLab TargetMenu hotkey on NPC A → **Torture**. Set initiator = you, torturer = NPC B, method pinch, tortured = A → Start.
   - Expected: B walks to A and strikes every 2 s.
   - `Papyrus.0.log` shows `[Injury_Engine_Torture] Begin` and `Torture ... pinching`, and torture narration plays.
3. Reopen the menu on B. The method shows **stop** → press Stop: `Finish ... reason:stopped by ...`, plus a `torture_order` event.
4. Repeat with whip, with "NPC must already carry a whip" off: a whip is lent and returned. Then fire, on an NPC who knows Flames: they learn Torture Flames and the hits are `fire`.
5. Save and load during a torture. Then test a victim collapse, and a combat start.
6. SkyrimNet webUI → Game Data Explorer → Refresh Actions. Ask an NPC to torture someone, then have the victim beg it to stop.
7. Bring `Papyrus.0.log`, `Injury_Engine.log`, `Magelight.log` and the SkyrimNet conversation and LLM logs. Resume from `checkpoints/2026-11-27-torture-panel/02-checkpoint.md`.
