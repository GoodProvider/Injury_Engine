# Checkpoint 01: SexLab "enable sexual parts" parse error

Repo: Injury_Engine · branch `main` · baseline `cafce3d` · uncommitted changes below

## Goal
SexLab's prompt "Do you wish to enable torture sexual parts?" → Yes should turn on
`injury_engine.body.include_sexual_parts` for good. In the user's test the parts stayed off and SkyrimNet reported a "parse error".

## Findings (logs: [logs/2026-12-01-09-46-42/](logs/2026-12-01-09-46-42/))
- [Papyrus.0.log:1454](logs/2026-12-01-09-46-42/Papyrus.0.log): `External_SetSexualParts: enabled:TRUE patched:False`. The DLL flag did flip ([Injury_Engine.log:315](logs/2026-12-01-09-46-42/Injury_Engine.log) `include sexual parts true`).
- [SkyrimNet_patchconfig_excerpt.log](logs/2026-12-01-09-46-42/SkyrimNet_patchconfig_excerpt.log): the patch arrived as `{\"injury_engine\":{\"body\":{\"include_sexual_parts\":TRUE}}}` and failed with `parse_error.101 ... last read: '{\'`.
- Cause 1: `papyrus.exe` keeps `\"` verbatim in string literals (seen in the old `.pex` string table).
- Cause 2: the short literal `"true"` was interned as `TRUE` (case-insensitive strings).
- Result: [settings.yaml](logs/2026-12-01-09-46-42/settings.yaml) still says `include_sexual_parts: false`. SexLab (`InjuryEngine::SexualParts`, which reads the config) keeps seeing the parts as off, and the next config load turns them off again.
- Same bug in the `Injuries_Decorator` None fallback `{\"sources\":[]}`.
- Not a bug: an earlier session's `spill ... slapping: ass hole full -> back`. Slapping's `part_weights` has `"ass hole": 0` (SexLab maps its "ass" to "ass hole"). The spill log line says "full" for "not reached" too.

## Changes (built and deployed)
- [SKSE_Source/src/Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp): new native `ConfigPatchBool(path, value)`. It takes a dotted path, lowercases it, and returns nested nlohmann JSON with a real bool.
- [Scripts/Source/Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc): declares the native.
- [Scripts/Source/Injury_Engine_Main.psc](../../Scripts/Source/Injury_Engine_Main.psc): `External_SetSexualParts` patches with `ConfigPatchBool(...)`, and the trace now prints `patch:`. `Injuries_Decorator` always calls `GetStateJson`, which returns `{"sources":[]}` for None.
- [KNOWLEDGEBASE.md](../../KNOWLEDGEBASE.md): new top entry. [docs/developers/papyrus.md](../../docs/developers/papyrus.md): updated the `External_SetSexualParts` row.
- `make dll` → `SKSE/Plugins/Injury_Engine.dll` (09:46). `make papyrus` → 7 `.pex` files, and a byte search finds no `\"` in any `Scripts/*.pex`.

## Not yet tested
- All of it in game.

## Next
1. In game, open the SexLab punish / torture panel, pick a sexual part, and answer Yes.
2. Papyrus.0.log should show `External_SetSexualParts: enabled:TRUE patched:TRUE patch:{"injury_engine":{"body":{"include_sexual_parts":true}}}`.
3. SkyrimNet.log should have no `parse_error`, and `overwrite/.../config/plugins/Injury_Engine/settings.yaml` should read `include_sexual_parts: true`. The dashboard toggle should be on, and SexLab should not ask again.
4. A pinch on the nipples should land on `nipples` in Injury_Engine.log.
5. Optional: update the SexLab KNOWLEDGEBASE entry (line 646) about the Injury Engine patch, then commit.
