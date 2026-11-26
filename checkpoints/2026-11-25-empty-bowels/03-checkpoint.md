# Checkpoint 03 — verified, released as 0.2.3

Repo: `c:\Skyrim\dev\mods\Injury_Engine` · branch `main` · baseline `5ca6b6f` (Release 0.2.2).

## Test result of 02
- The developer verified the "Bowels empty at death (%)" setting in game (02 Next steps 1–5).

## Changes
- Version 0.2.3 in `Makefile`, `manifest.json`, `manifest.yaml`, `CMakeLists.txt`, `version.rc` (`check-version.py` passes).
- `CHANGELOG.md`, `CHANGELOG-developer.md`, `CHANGELOG-player.md`: 0.2.3 entries (setting, `soil_chance` → `soil_scale`
  rename for third-party JSON authors, shipped weights, default 40% → 10%).
- `release-checkpoint.xml`: base 0.2.2, next 0.2.3.
- Commit "Prepare 0.2.3", then `make release SHELL=cmd.exe` → `versions/Injury_Engine 0.2.3.7z`, then commit
  "Release 0.2.3" (info.json, DLL, .pex).

## Next (maintainer)
1. `git tag 0.2.3`, `git push --tags` / push `main`.
2. GitHub Release 0.2.3: attach `versions/Injury_Engine 0.2.3.7z`, body = the 0.2.3 section of `CHANGELOG-player.md`.
