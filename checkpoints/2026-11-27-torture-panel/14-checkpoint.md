# Torture panel checkpoint 14 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–13 and
review-02 is still uncommitted in the same tree (plus `../SkyrimNet_SexLab` YAMLs + CHANGELOG from 13).

## Goal

Bug report: in the last torture, Coralyn was in bleedout several times (or near it) but the torture never stopped.

## Findings

Snapshot [logs/2026-11-28-18-42-35/](logs/2026-11-28-18-42-35/) ([MANIFEST.txt](logs/2026-11-28-18-42-35/MANIFEST.txt)):
- [Injury_Engine.log:1690](logs/2026-11-28-18-42-35/Injury_Engine.log#L1690) `downed Coralyn (29000D95) at 17.7/150.0:
  bleedout` (18:38:03), then `stood up, back into bleedout` at 1760, 1981 and on through 18:38:32.
- [Papyrus.0.log:2211](logs/2026-11-28-18-42-35/Papyrus.0.log#L2211) `Begin ... Nia The Nerd -> Coralyn Fire strikes:0`;
  slot still ticking at [2774](logs/2026-11-28-18-42-35/Papyrus.0.log#L2774) (`elapsed:49.78`), no `reason:collapsed`.
- Earlier whipping (strikes:9) ended normally with `reason:Done` (line 2032): the hits change from 13 works.

**Root cause:** the DLL downs a victim only with the `BleedOutStart` graph event; Papyrus `Actor.IsBleedingOut()` reads
the life state, which stays normal. So `StopReason` never saw the collapse, and `Cower` (every 3 s) sent `IdleCowering`
to the downed victim, standing her up; the DLL put her back down once a second.

## Results (DLL built 18:43, Papyrus compiled 18:43; not tested in game)

| Part | Change |
|---|---|
| [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) / `.h` | `IsDowned(actor)` = `g_downed` (under `g_lock`) or life-state bleedout or graph bool `IsBleedingOut` |
| [Papyrus_Engine.cpp](../../SKSE_Source/src/Papyrus_Engine.cpp), [Injury_Engine_Engine.psc](../../Scripts/Source/Injury_Engine_Engine.psc) | native `IsDowned` |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `StopReason`: `IsDowned(victim)` → `collapsed` |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `Cower`, `ReleaseVictim`, `BeginTorture` use `IsDowned` |
| Docs | KNOWLEDGEBASE entry, CLAUDE.md (collapse), CHANGELOG.md, CHANGELOG-player.md |

## Not yet tested (risks)

1. Fire hits on a downed victim: the chain keeps casting until the 0.5 s slot tick sees the collapse; expect at most a
   tick of extra torture.
2. Whether the bleedout idle alone holds once cowering stops (expect no more `stood up` lines; if they continue, a
   hit reaction or the still package 0x828 is standing her up).
3. Checkpoint 13 risks 1–4 still open (missing GLOB in SkyrimNet without Injury_Engine, etc.).

## Next

1. MO2 loads this folder's `SKSE/Plugins/Injury_Engine.dll` and `Scripts/*.pex` (no stale copies in overwrite);
   verbose logging on.
2. Start a 12+ (until stopped) fire or whip torture and let it run until the victim collapses.
3. `Papyrus.0.log`: `Finish: ... reason:collapsed` within ~0.5 s of `Injury_Engine.log` `downed ... bleedout`; the
   `action.end_collapsed` line is narrated; few or no `stood up, back into bleedout` lines.
4. The victim stays down until health recovers (`downed ... recovered`), then stands.
5. While she is still down, try to start another torture on her: `BeginTorture ... is down`, refused.
6. Checkpoint 13's Next items 2–6 (hits pulldown, YAML 3 / 9 / many, SexLab Whip actions hidden) if not done.
7. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `15-checkpoint.md`.
