# Checkpoint 03: test results; regen at game speed; overlay shows all real damage

Repo `Injury_Engine` / branch `main` / baseline `dc68ba0` (uncommitted: checkpoint-02 diagnostic + this step)

## Test (user, 2026-12-12 07:20–07:28, Nia, verbose on)
Logs: `logs/2026-12-12-0728/` (`Injury_Engine.log`, `Papyrus.0.log`).
- Whipped to collapse: `downed ... at 21.3/163.0` 07:21:31; `held:` lines show regen raising health while down
  (torture 145 → 140); `recovered at 25.2/163.0` 07:22:17 (46 s). Regen does run during the graph-only bleedout.
- Passive healing at `regen_rate` 10: `convert ... budget:~1.0` → 1 torture point per ~7 s; 143 → 96 points in 5 real
  minutes; game time added ~2. A full collapse ≈ 20 real minutes. User: passive torture healing should match the
  game's own passive healing.
- Healing Hands: 96 → 18 points (`full_speed:true`). Health then 135.5/163 (82%), held by those 18 points.
- Mace (Precision `NPC Head` → face): face had no torture (`face types after replacement: whipping:0`), so
  nothing was replaced; real points reached ~65 while the overlay's red segment (replaced only) stayed 1–5%.
  User: show all real damage for tortured actors.
- Whipped again: collapsed at 23.3/163 with torture 36 + real 65 (real counts toward the 15% line); Healing Hands
  raised her at 07:28:21.
- Not tested this run: a Director / panel start while down (the silent refusal from checkpoint-02 finding 1).

## Changes
- `regen_rate` default 10 → 100: `whipping.json` settings, `manifest.yaml` (default + description),
  `Injury_Engine_Main.psc` (property + `DefaultNumber` fallback), `InjuryEngine.cpp` `g_regenRate`, README table.
  The saved dashboard config (`overwrite/.../config/plugins/Injury_Engine/settings.yaml`) is empty, so the default applies.
- Overlay: `OverlayJson` sends `real` = min(`RealTotal`, 100) / 100 per actor; the page draws the red segment from
  `real` (fallback `replaced / max`), still capped so red + torture fill stay inside the bar; a bar still retires
  when the torture is healed or replaced away.
- Docs: CLAUDE.md overlay paragraph, `docs/developers/overlay.md`, `docs/reference/json-keys.md`; KNOWLEDGEBASE entry.
  Changelogs not touched (no unreleased section; the release skill writes them).
- Kept the verbose `downed ... held:` diagnostic.

## Deployed
`make dll` OK → `SKSE/Plugins/Injury_Engine.dll` 2026-12-12 07:38:50; `make papyrus` OK →
`Scripts/Injury_Engine_Main.pex` 07:38:51; overlay page edited in place; no shadowing copies in overwrite.

## Next (in-game, user)
1. Whip an NPC to collapse, stop: she should stand within seconds, and the torture bar should drain at about the
   NPC's normal regen speed.
2. Torture a few parts, then hit an untortured part (e.g. the head) with a mace: the red segment grows with every
   real hit, the torture fill follows it, never past the bar's end.
3. Optional: try a Director / panel torture start while she is down (expect a refusal; still silent).
Agent then: snapshot logs, check `convert ... budget` (~10x the old ~1.0) and overlay pushes.
