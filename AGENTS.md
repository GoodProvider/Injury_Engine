# AGENTS.md

Agent guidance for Injury_Engine (per-body-part injury tracking for SkyrimNet: real damage by type, torture damage, and a padded whip).

## General instructions
The agent's job is not finished until the latest changes are ready for testing in Skyrim.
If this is possible step by step instructions should be left for the developer.

**Deploy before you stop.** This repo is the MO2 mod folder (`Injury_Engine`). After C++, Papyrus, or injury JSON work, always ship the files the game loads:

1. **DLL** — `make dll` → [SKSE/Plugins/Injury_Engine.dll](SKSE/Plugins/Injury_Engine.dll) (CMake copies the build output here; do not hand-copy from `build/` elsewhere).
2. **Injuries** — [SKSE/Plugins/Injury_Engine/injuries/<group>/*.json](SKSE/Plugins/Injury_Engine/injuries/) and [races.json](SKSE/Plugins/Injury_Engine/races.json) (edit in place; no separate packaging step).
3. **Papyrus** — VS Code task **`compile: papyrus`** ([.vscode/tasks.json](.vscode/tasks.json); agents run its `papyrus.exe compile ...` line from the repo root) → [Scripts/*.pex](Scripts/) (writes into this repo, not into overwrite).

If a fix “does nothing” in-game, confirm MO2 is loading this folder (not a disabled release copy) and that overwrite has no stale `Injury_Engine` DLL or `.pex` shadowing it. See [KNOWLEDGEBASE.md](KNOWLEDGEBASE.md) (.pex vs .dll deploy).

## What this is

Per-body-part injury tracking for SkyrimNet. Every hit wounds a body part: real damage is classified by type (slashing / piercing / bludgeoning / burning / freezing / shocking / mauling / falling / generic, plus types other mods ship as injury JSON) and torture (whipping, pinching, slapping, pulling, punching, companion fire / frost / shock; the padded whip is one torture source) holds health down without killing. `Injury_Engine.dll` (`InjuryEngine`) tracks injury per source per part (co-saved; each part counts its worst torture type), reads all wound data and text from `SKSE/Plugins/Injury_Engine/injuries/<group>/*.json` (race groups: `races.json`), Papyrus narrates hits, torture scenes, healing and killing blows, prompts tell the LLM how wounds look and feel, and a Magelight UI overlay (Magelight UI is a required dependency; the overlay itself is a setting) shows the bars. Architecture and Form IDs: [CLAUDE.md](CLAUDE.md).

## Key paths

| Path | Role |
|------|------|
| `Scripts/Source/` | Papyrus source |
| `Scripts/` | Compiled `.pex` |
| `skyrimse.ppj` | Pyro project (fallback only; its imports are mirrored as `-h` dirs in `.vscode/tasks.json`) |
| `SKSE_Source/` | C++ SKSE plugin → `SKSE/Plugins/Injury_Engine.dll` |
| `Scripts/Source/Injury_Engine_Engine.psc` | Papyrus natives of the DLL |
| `Spriggit/Injury_Engine/` | ESP source of truth (`Injury_Engine.esp` is built) |
| `SKSE/Plugins/Injury_Engine/injuries/` | Injury data + text per source (`whipping.json`, `slashing.json`, ...; schema in `guide.md`) |
| `SKSE/Plugins/SkyrimNet/external/goodprovider.injuryengine/` | Beta 25 LLM plugin (prompts; folder name = `manifest.json` `id`) |
| `SKSE/Plugins/SkyrimNet/config/plugins/Injury_Engine/manifest.yaml` | Dashboard settings schema (`Plugin_Injury_Engine`, `injury_engine.*`) |
| `Magelight/Injury_Engine/views/overlay/index.html` | Injury overlay page |

Repo root: `c:\Skyrim\dev\mods\Injury_Engine`.

### Logs (this machine)

Documents is OneDrive-redirected — not `%USERPROFILE%\Documents\...`.

| Log | Path |
|-----|------|
| Crash Logger | `C:\Users\bhuff\OneDrive\Documents\my games\Skyrim Special Edition\SKSE\crash-*.log` |
| Injury_Engine (DLL, `plugin.cpp` spdlog) | `C:\Users\bhuff\OneDrive\Documents\my games\Skyrim Special Edition\SKSE\Injury_Engine.log` |
| Magelight UI (host, views, page errors) | `C:\Users\bhuff\OneDrive\Documents\my games\Skyrim Special Edition\SKSE\Magelight.log` |
| Papyrus (`Trace` → `Debug.Trace`) | `C:\Users\bhuff\OneDrive\Documents\my games\Skyrim Special Edition\Logs\Script\Papyrus.0.log` |
| SkyrimNet conversation (dialogue history) | `C:\Skyrim\dev\overwrite\SKSE\Plugins\SkyrimNet\logs\conversation_log.log` |
| SkyrimNet LLM requests (full prompts sent) | `C:\Skyrim\dev\overwrite\SKSE\Plugins\SkyrimNet\logs\openrouter_input.log` (rotated: `openrouter_input.<timestamp>.log`) |
| SkyrimNet LLM responses | `C:\Skyrim\dev\overwrite\SKSE\Plugins\SkyrimNet\logs\openrouter_output.log` (rotated: `openrouter_output.<timestamp>.log`) |
| SkyrimNet (last resort; ask first) | `C:\Users\bhuff\OneDrive\Documents\my games\Skyrim Special Edition\SKSE\SkyrimNet.log` |

The `SkyrimNet\logs\` files are several MB each; grep them or read the tail instead of loading them whole.

Relative paths for other machines: [docs/reference/papyrus-rules.md](docs/reference/papyrus-rules.md).

## Documentation map

| Job | Read |
|-----|------|
| Players / settings / install | [README.md](README.md) |
| Architecture, flow, Form IDs | [CLAUDE.md](CLAUDE.md) |
| Prompts | [docs/authors/prompts.md](docs/authors/prompts.md) |
| Adding a weapon mod's own injury text | [docs/authors/custom-weapons.md](docs/authors/custom-weapons.md) |
| LLM actions (YAML: `TortureBegins` / `TortureStops`, `Stop_Fighting`, `Stop_Fighting_by_Yielding`, `Start_Fighting`) | [docs/authors/actions.md](docs/authors/actions.md) |
| Papyrus / ESP / settings | [docs/developers/papyrus.md](docs/developers/papyrus.md) |
| SKSE plugin / Magelight UI overlay | [docs/developers/overlay.md](docs/developers/overlay.md) |
| Quirks | [KNOWLEDGEBASE.md](KNOWLEDGEBASE.md) |
| Precision (physics melee hits): why swings miss, its API, body part detection | [notes/precision/README.md](notes/precision/README.md) |
| Accurate Projectile Collision (arrows / spells hit Precision ragdolls): effects, projectile body part detection | [notes/SkyrimSE_AccurateProjectileCollision/README.md](notes/SkyrimSE_AccurateProjectileCollision/README.md) |
| Release (version sources, changelogs, packaging) | [release-guide.md](release-guide.md); agent skill `.claude/skills/release/SKILL.md` |

### Canonical contracts (do not restate elsewhere)

| Topic | File |
|-------|------|
| Papyrus language / naming / traces | [docs/reference/papyrus-rules.md](docs/reference/papyrus-rules.md) |
| JSON keys (decorator, `heal`, overlay) | [docs/reference/json-keys.md](docs/reference/json-keys.md) |
| No numbers in narration | [docs/authors/prompts.md](docs/authors/prompts.md#no-numbers) |

## Compile

- Papyrus: VS Code task **`compile: papyrus`** (`c:/Skyrim/tools/papyrus-compiler/papyrus.exe compile -nocache -i Scripts/Source -o Scripts -h ...`, header dirs in [.vscode/tasks.json](.vscode/tasks.json); later `-h` wins), or `make papyrus` (the same command; `make release` runs it). Not Pyro.
- SKSE: `make dll` (CMake + vcpkg, `VCPKG_ROOT` set; CommonLibSSE is MinLL/CommonLibVR 4.39.5 (MIT) from the overlay port `SKSE_Source/vcpkg-ports/commonlibsse-ng-fork`; a clean configure builds it, ~6 min). See [docs/developers/overlay.md](docs/developers/overlay.md).
- ESP: `make esp` (Spriggit → `.esp`); `make serialize` after xEdit edits.
- Release: `make release` (version check, `info.json`, FOMOD, dll, esp, pack) → `versions/Injury_Engine <version>.7z`. See [release-guide.md](release-guide.md).

Tools: papyrus-compiler (`c:/Skyrim/tools/papyrus-compiler/papyrus.exe`), Spriggit (`SpriggitCLI/`, fetched by `updateSpriggit.bat`), `tools/patch_nif_paths.py`.

## Commit messages

First ~72 characters summarize the commit. Prefer a multi-line body with concrete bullets (paths, keys, setting names).

## Standing rules

- **Nexus first:** search the dependency's Nexus page before investigating blind.
- **Knowledgebase:** consult [KNOWLEDGEBASE.md](KNOWLEDGEBASE.md) before changes; append new quirks after sessions.
- **User scratch:** `z-*` files and directories (repo root) are local scratch. Never ingest, treat as ship set, changelog, or commit.
- **No numbers in narration:** LLM-facing text uses descriptive stages, never digits or percentages.
- **INI load order:** Skyrim.ini then SkyrimPrefs.ini (last wins).
- **SE ≠ VR** — never assume parity.

### Top gotchas (see KNOWLEDGEBASE for detail)

Magelight pages load by absolute path from `Data/Magelight/<modId>/`; never call SKSE `AddTask` from a Magelight DOM-ready or JS callback; Papyrus default args are filled at the caller's compile; ESL FormIDs are signed in Papyrus; decorators return empty in action eligibility; `.pex` and `.dll` deploy in opposite directions; Wait() under 100ms unreliable; non-auto properties blank on load.

## Safety rules

### Never

- Delete game/config install dirs or Bethesda registry keys
- Write ESP/ESM/ESL/BSA/BA2 directly (use Spriggit: `make esp` / `make serialize`)

### Requires confirmation

- Edits in game/config directories; Skyrim INIs; SKSE plugin INIs; load-order files; destructive shell on those trees

### General

- Review diffs before applying; the user knows modding/INI; propose KNOWLEDGEBASE entries when risk patterns appear

## Confidence (mandatory before game/script/ESP changes)

1. State confidence 0–100% and assumptions
2. Investigate: KNOWLEDGEBASE, sources, web for SE/VR quirks
3. Target ≥ 90%; if lower, document gaps
4. Never assume SE = VR

| Range | Action |
|-------|--------|
| 95–100% | Proceed with confirmation |
| 80–94% | Proceed with caveats |
| 60–79% | Research more |
| < 60% | Do not proceed |

Checklist: KB → sources → web → rollback.
