# Checkpoint 01 — empty bowels at death setting

Repo: `c:\Skyrim\dev\mods\Injury_Engine` · branch `main` · baseline `5ca6b6f` (Release 0.2.2) · uncommitted.

## Goal
Let the player set, from the SkyrimNet dashboard, how likely a killing-blow narration says the victim's bowels empty
(`death.soil` line, chance `death.soil_chance` in each injury JSON / race-group `common.json`).

## Decisions
- New setting `injury_engine.death.soil_scale` ("Bowels empty at death (%)", float 0..100, default 50, category
  Narration). It is the only gate: there was no existing bowels on/off toggle (searched manifest, Papyrus, C++, JSON), and
  none was added.
- It scales the JSON chance `j` (user's rule: setting 0 or JSON 0 = off, setting 100 with JSON > 0 = always):
  - `S <= 50`: `j * S / 50`; `S > 50`: `j + (1 - j) * (S - 50) / 50`. So the default of 50 keeps the JSON chances as
    they are (0.4 humanoid, 0.1–0.3 dragons / elementals / spirits). Undead (`humanoid_undead` 0) and `draining` (0) never
    soil.

## Changes
- [manifest.yaml](../../SKSE/Plugins/SkyrimNet/config/plugins/Injury_Engine/manifest.yaml): new field after "Death Narration".
- [whipping.json](../../SKSE/Plugins/Injury_Engine/injuries/humanoid/whipping.json) `defaults.soil_scale: 50`.
- [InjuryEngine.h](../../SKSE_Source/include/InjuryEngine.h) / [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp):
  `g_soilScale` (atomic, since `DeathText` runs from the death sink without `g_lock`), `ScaledSoilChance`, `SetSoilScale`
  (clamped 0..100, debug log `soil scale N%`); `DeathText` uses the scaled chance and debug-logs
  `death soil chance X (scale N%)`.
- [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp) native `SetSoilScale`;
  [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) declaration;
  [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc) `ApplyPluginConfig` reads and passes it, and the
  trace line shows `soil:`.
- Docs: README settings table, [docs/developers/papyrus.md](../../docs/developers/papyrus.md),
  [injuries/guide.md](../../SKSE/Plugins/Injury_Engine/injuries/guide.md) (`soil_chance`), CLAUDE.md (Killing blows).
  CHANGELOG not touched (no Unreleased section; leave it to the release skill).

## Results
- `make dll` built cleanly → `SKSE/Plugins/Injury_Engine.dll` (2026-11-25 08:06).
- `make papyrus` compiled all 5 scripts → `Scripts/*.pex` (08:07).
- Logs: none snapshotted (feature work, no logs reviewed); no `logs/` folder this session.

## Not yet tested
- Nothing has been tested in game yet.

## Next
1. Start the game through MO2 and open the SkyrimNet dashboard: "Bowels empty at death (%)" shows under Narration with 50.
2. Turn verbose logging on, save settings: `Papyrus.0.log` `ApplyPluginConfig` shows `soil:50`, `Injury_Engine.log` shows `soil scale 50.0%`.
3. Set 100, kill a few bandits with a sword: every death narration ends with a bowels line. Kill a draugr or skeleton: no bowels line.
4. Set 0: no bowels lines at all. Set 50: about 4 in 10 humanoid deaths.
5. Snapshot `Injury_Engine.log` and `Papyrus.0.log` into `checkpoints/2026-11-25-empty-bowels/logs/<timestamp>/` if anything looks wrong.
6. Then commit (and add a CHANGELOG entry for the next release).
