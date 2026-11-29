# Torture panel checkpoint 16 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–15 and
review-02 is still uncommitted in the same tree.

## Goal

In the play test, torture punches stopped landing once the victim crouched (cowering or covering). The user runs
**Precision** (`../Precision`, 2.0.6). Write notes in `notes/precision/` on Precision's code, mainly on how
Injury_Engine can use it to detect which body part a hit lands on. Notes only, no code.

## Findings

Snapshot [logs/2026-11-29-09-15-15/](logs/2026-11-29-09-15-15/) ([MANIFEST.txt](logs/2026-11-29-09-15-15/MANIFEST.txt)):
- Checkpoint 15's DLL is live. The low-victim check fires on the cowering Coralyn: "is low, aiming down (chest at
  0.43 of its height)" ([Injury_Engine.log:318](logs/2026-11-29-09-15-15/Injury_Engine.log#L318)).
- The punch torture (09:03:48) landed 25 of 27 swings. Swings 22 and 23 missed
  ([Injury_Engine.log:1017-1023](logs/2026-11-29-09-15-15/Injury_Engine.log#L1017)), and then
  `2 swings missed at 76, stepping in to 40` ([1027](logs/2026-11-29-09-15-15/Injury_Engine.log#L1027)) brought the
  hits back ([1054](logs/2026-11-29-09-15-15/Injury_Engine.log#L1054)).
- The logs end at 09:04:24, so the full failure the user saw is **not** in this snapshot. There is no covering-pose
  switch in it either: the victim was still at progress 0 at
  [Papyrus.0.log:1399](logs/2026-11-29-09-15-15/Papyrus.0.log#L1399).

Precision source ([github.com/ersh1/Precision](https://github.com/ersh1/Precision) `main`, the same 2.0.6). Details
are in the notes:
- Precision hits end in vanilla `DealDamage` (37673 / 38627), the function our `ProcessHitData` hook is in, so torture
  classification works under Precision.
- While a swing has a Precision collision, vanilla hit detection is off. A capsule that passes over a crouched
  ragdoll means no hit.
- Precision pitches NPC swings (`Collision_PitchMult`) only toward a combat target. Torturers swing level, and our
  checkpoint-15 `SetLooking` is not what Precision reads.
- `bNoPlayerTeammateAttackCollision` (on in the user's settings) drops follower ↔ follower and player ↔ follower
  contacts, in or out of combat.
- `ToggleDisableActor(victim)` makes the victim unhittable. Don't use it.
- A pre-hit callback gives the struck rigid body. Its node name gives the body part, on the main thread, right
  before the same `DealDamage` call.

## Results

| Part | Change |
|---|---|
| [notes/precision/](../../notes/precision/README.md) | New: `README.md`, `hit-pipeline.md`, `api.md`, `body-part-detection.md` (design: pre-hit callback → bone → part via a per-group `body.json` `nodes` list → stash → `ProcessHitData` / `OnDamage(..., preferredPart)`), `crouched-victim-misses.md` (fixes ranked: set `Collision_PitchMult` ourselves; land missed swings directly when Precision is active; teammate filter; avoid `ToggleDisableActor`) |
| [KNOWLEDGEBASE.md](../../KNOWLEDGEBASE.md) | "Precision decides melee hits (2026-11-29)" |
| [AGENTS.md](../../AGENTS.md) | Documentation map row for the notes |

No DLL, Papyrus or ESP changes this session. The deployed build is still checkpoint 15's.

## Not yet tested (risks)

1. Checkpoint 15 risks 1–5 are still open. Risk 1 is now likely: with Precision, `SetLooking` probably does nothing
   for hit detection.
2. The body-part design is untested. Creature bone names in particular need an in-game log pass.
3. The notes' line numbers point to Precision `main` as of 2026-11-29. They will drift if Precision updates.

## Next

1. Decide which to implement first:
   - (a) `Collision_PitchMult` toward the victim during torture swings, replacing `SetLooking`;
   - (b) a direct-land fallback for missed punch, slap and whip swings when Precision is active;
   - (c) Precision body-part detection.
   The recommended order is (a), then (b), then (c).
2. When you reproduce the punch failure, keep the game running until it happens, then bring `Injury_Engine.log` and
   `Papyrus.0.log` (with verbose logging on). Precision's MCM debug draw (`bDebug`, weapon capsule, hit node
   collisions) shows whether the fist passes over the ragdoll.
3. Note whether the torturer and the victim were both followers. If so, it is the teammate filter, not the pose.
4. Checkpoint 15's in-game steps (whip to collapse, the cower → cover switch at half progress) still apply.
5. Resume from `17-checkpoint.md`.
