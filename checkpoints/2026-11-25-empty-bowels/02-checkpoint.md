# Checkpoint 02 — bowels slider is a humanoid's chance

Repo: `c:\Skyrim\dev\mods\Injury_Engine` · branch `main` · baseline `5ca6b6f` (Release 0.2.2) · uncommitted (01 + 02).

## Goal
The dashboard slider shows what the player gets: the chance that a humanoid's bowels empty at death (default 10%).
Every other creature group's JSON is relative to humanoid (humanoid weight 1).

## Test result of 01 (logs/2026-11-26-08-04-33)
- 0% worked: deaths of Camilla and Sigrid logged `death soil chance 0.00 (scale 0%)`
  ([Injury_Engine.log](logs/2026-11-26-08-04-33/Injury_Engine.log) lines 5674, 13797).
- 100% was never actually exercised. The setting arrived (`soil scale 100.0%` line 715, Papyrus `soil:100`
  [Papyrus.0.log](logs/2026-11-26-08-04-33/Papyrus.0.log) line 1165), but in that window (07:53:55–07:54:29) the only
  actor who went down was Lucan Valerius. He is essential: bleedout below 0 health (line 3355), no death event, healed and
  forgotten at 07:55:30 (line 8391). So there was no death narration at all. This went into KNOWLEDGEBASE ("Essential NPCs get
  no killing-blow narration").

## Decisions
- Setting `injury_engine.death.soil_chance` ("Bowels empty at death (%)", float 0..100, default 10, category
  Narration). The 01 path `death.soil_scale` was renamed, so the old 50 / 100 values don't carry over. Still no toggle.
- JSON key `death.soil_chance` → `death.soil_scale`, a weight relative to humanoid. Chance = `min(1, setting / 100 × weight)`;
  weight 0 or setting 0 = never.
- Conversion = old chance / 0.4 (ratios kept):
  - 1: every humanoid source except draining; groups beast_humanoid, bird, humanoid_werewolf, quadruped.
  - 0.75: construct, dragon, dragon_undead, humanoid_vampire, insectoid.
  - 0.5: crustacean, dragon_skeletal, fish, plant, tentacled.
  - 0.25: elemental, spectral_dragon, spirit.
  - 0: humanoid `draining.json`, humanoid_undead.

## Changes
- 35 injury JSON files: `soil_chance` → `soil_scale` (15 humanoid sources incl. nested `falling.json`, 20 `common.json`).
  [whipping.json](../../SKSE/Plugins/Injury_Engine/injuries/humanoid/whipping.json) `defaults.soil_chance: 10`.
- [manifest.yaml](../../SKSE/Plugins/SkyrimNet/config/plugins/Injury_Engine/manifest.yaml): field rewritten (path,
  default 10, description lists the creature ratios).
- [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp): `g_soilChance` (atomic, 10), `SoilChance(weight)`,
  `SetSoilChance`; `DeathText` reads `death.soil_scale`, debug `death soil chance X (humanoid N%, weight W)`; load
  debug `soil chance N%`. [InjuryEngine.h](../../SKSE_Source/include/InjuryEngine.h),
  [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp) native `SetSoilChance`,
  [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc),
  [Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc) `ApplyPluginConfig` (trace `soil:`).
- Docs: README row, [docs/developers/papyrus.md](../../docs/developers/papyrus.md),
  [injuries/guide.md](../../SKSE/Plugins/Injury_Engine/injuries/guide.md) (`soil, soil_scale`), CLAUDE.md (Killing blows),
  KNOWLEDGEBASE (essential NPCs).

## Results
- `make dll` clean → `SKSE/Plugins/Injury_Engine.dll` 2026-11-26 08:05; `make papyrus` → `Scripts/*.pex` 08:05.
- All injury JSON parses; no `soil_chance` key left in the JSON except the setting default in `whipping.json`.

## Not yet tested
- Everything in game.

## Next
1. Dashboard: "Bowels empty at death (%)" shows 10 (the old 50 / 100 value is gone, since the path is new).
2. Verbose on, save settings: `Injury_Engine.log` `soil chance 10.0%`, Papyrus `ApplyPluginConfig ... soil:10`.
3. Set 100 and kill **non-essential** humanoids (bandits): every death narration ends with a bowels line, log
   `death soil chance 1.00 (humanoid 100%, weight 1.00)`.
4. At 100: a wolf always gets the line (weight 1), a spriggan about half (0.5), a draugr never (0).
5. Set 0: never. At 10: roughly 1 in 10 bandit deaths.
6. If wrong, snapshot `Injury_Engine.log` + `Papyrus.0.log` into `logs/<timestamp>/`. Then commit and add a CHANGELOG
   entry (JSON key rename `soil_chance` → `soil_scale` matters to third-party injury JSON authors).
