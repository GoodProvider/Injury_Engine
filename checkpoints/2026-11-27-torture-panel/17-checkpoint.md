# Torture panel checkpoint 17 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–16 and
review-02 is still uncommitted in the same tree.

## Goal

Review [extern/SkyrimSE_AccurateProjectileCollision/](../../extern/SkyrimSE_AccurateProjectileCollision/) (APC 2.0.1)
and write notes in `notes/SkyrimSE_AccurateProjectileCollision/` on how Injury_Engine can use it. Notes only, no
code. It complements checkpoint 16's Precision notes (melee).

## Logs

None needed (source review only). No loose files were in `logs/`, so no snapshot folder was made. The last snapshot
is still [logs/2026-11-29-09-15-15/](logs/2026-11-29-09-15-15/).

## Findings

- APC is not installed in MO2 (`mods/`, overwrite). Precision 2.0.6 is installed.
- APC registers only two Precision V4 callbacks
  ([Hooks.hpp:25-26](../../extern/SkyrimSE_AccurateProjectileCollision/src/Hooks.hpp#L25)). The layer setup adds
  `kProjectile` / `kConeProjectile` / `kSpell` to Precision's Body layer, and the filter comparison stops those
  layers from hitting a Precision-active, non-hittable character controller
  ([Core/Main.hpp:13-66](../../extern/SkyrimSE_AccurateProjectileCollision/src/Core/Main.hpp#L13)). It has no hit
  logic, no API of its own and no events. Hits stay vanilla.
- So no Precision pre-hit callback fires for projectiles. A projectile's bone must come from `Projectile::AddImpact`
  (vfunc 0xBD) / `ImpactData::colObj`, mapped clone → original with `GetOriginalFromClone`.
- Cone layer trap: it is added to the Body layer under `bEnableArrow` but cut from the capsule under `bEnableSpell`.
- `TESLoadGameEvent` sink in [Events.cpp](../../extern/SkyrimSE_AccurateProjectileCollision/src/Events.cpp) is
  never registered (dead code).
- Our torture spells aim at Spine2, which works well under APC (the bone is live while the victim cowers). The 0.6 s
  direct-land fallback covers misses. A part taken from the impact would always be the torso, so torture spells keep
  their `part_weights` roll.

## Results

| Part | Change |
|---|---|
| [notes/SkyrimSE_AccurateProjectileCollision/](../../notes/SkyrimSE_AccurateProjectileCollision/README.md) | New: `README.md`, `how-it-works.md`, `effects-on-injury-engine.md`, `body-part-detection.md` (design: `AddImpact` vfunc hook on the projectile vtables → node → original → shared `body.json` `nodes` map → stash → `OnDamage(..., preferredPart)`; arrow shortcut via `HitData.sourceRef` / `hitPosition` to verify first) |
| [KNOWLEDGEBASE.md](../../KNOWLEDGEBASE.md) | "Accurate Projectile Collision: projectiles hit Precision ragdolls (2026-11-29)" |
| [AGENTS.md](../../AGENTS.md) | Documentation map row for the notes |

No DLL, Papyrus or ESP changes. The deployed build is still checkpoint 15's.

## Not yet tested (risks)

1. Checkpoint 16's risks still apply (checkpoint 15 risks 1–5; the Precision body-part design).
2. The APC notes are untested: thread of `AddImpact`, beams under APC, `HitData.sourceRef` for arrows, and whether
   clones keep bone names are all open (`body-part-detection.md` "Open questions").

## Next

1. Checkpoint 16's Next is unchanged: decide (a) `Collision_PitchMult` toward the victim, (b) a direct-land
   fallback for missed melee swings under Precision, (c) Precision body-part detection. Projectile body part goes
   after (c), because it shares the bone → part map.
2. To test APC: install it (Nexus 188551) next to Precision, then with verbose logging shoot a cowering torture victim
   and run a Torture Flames chain. Bring `Injury_Engine.log` + `Papyrus.0.log`.
3. Reproduce the punch failure from checkpoint 16 (keep the game running until it happens; note whether both actors
   are followers).
4. Resume from `18-checkpoint.md`.
