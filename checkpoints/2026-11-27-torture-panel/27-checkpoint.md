# Torture panel checkpoint 27 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · the work from checkpoints 01–27 and review-02 is committed
in this session.

## Goal

Read the wolf / troll log pass (checkpoint 26 Next 5), add the creature `nodes` it shows, and commit.

## Findings

Logs: [logs/2026-11-29-13-51-01/](logs/2026-11-29-13-51-01/) ([Injury_Engine.log](logs/2026-11-29-13-51-01/Injury_Engine.log)).

- Wolf FF000EF0, `WolfRace -> quadruped` (line 341), hit by the player's Flames (00012FCD). Its impacts struck real
  bones, `Canine_Head` (lines 342, 1234, 1399), `Canine_RBackLegPalm` (674) and `Canine_Spine3` (973), and every one
  gave `capsule / no part` because quadruped had no `nodes`. APC works on creatures; only the data was missing.
- Troll FF000EF2, `TrollRace -> beast_humanoid` (line 1798), uses humanoid bone names (`NPC Spine2`, `NPC Head`,
  `NPC Spine1`, `NPC L UpperArm`, `NPC COM`). Precision melee (line 2276) gave `node 'NPC Spine2 [Spn2]' -> part none`.
- Humanoid is unaffected: 29000D95 → `left leg` via `NPC L Thigh` (line 4024). There are no errors in the log.
- The pause fix from checkpoint 26 was not retested in this pass.

## Results (not yet tested in game)

- [beast_humanoid/body.json](../../SKSE/Plugins/Injury_Engine/injuries/beast_humanoid/body.json): humanoid's six core
  `nodes` lists.
- [quadruped/body.json](../../SKSE/Plugins/Injury_Engine/injuries/quadruped/body.json): only the bones the log showed:
  head `Canine_Head`, back `Canine_Spine`, hind legs `Canine_LBackLeg` / `Canine_RBackLeg` (the left side is mirrored).
  Front legs, neck, tail and the non-canine skeletons (bear, horse, sabre cat, ...) are still unmapped and fall back to
  `part_weights`.
- Docs: CLAUDE.md (Precision paragraph), guide.md, CHANGELOG.md, CHANGELOG-player.md.
- No DLL, Papyrus or ESP change.
- Commit: everything except `extern/` (a nested third-party APC git clone) and `z-*` scratch.

## Not yet tested (risks)

1. Wolf and troll part mapping in game.
2. Carried from 26: the pause fix, waiting / sleeping ageing out the stash, Lightning Bolt, a start without Precision.

## Code left

Data only: the remaining creature `nodes` lists, which need log lines first.

## Next

1. Verbose logging on. Cast Flames on a wolf: expect `projectile impact ... node 'Canine_Head' -> part head`. Hit a troll
   with a sword: expect `precision hit ... -> part <struck part>`, with the narrated part matching.
2. For more nodes, hit a wolf's front legs and tail, a bear, a horse, a sabre cat and a dragon, and bring the
   `node '...'` lines.
3. Checkpoint 26 Next 2–4 (pause test, no-pause test, arrow / real Flames regression).
4. Bring `Injury_Engine.log` and `Papyrus.0.log`, and resume from `28-checkpoint.md`.
