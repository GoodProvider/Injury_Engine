# Torture panel checkpoint 24 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–23 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoint 23 (free Torture Frostbite / Flames / Sparks casts land on the projectile impact part).
User report:

| Test | User verdict |
|---|---|
| Torture frost near the head | correct: narrated lips |
| Torture frost at the right leg | correct: right leg |
| Torture fire at the left leg | correct: left leg |
| Torture sparks at the head | correct: face |
| Fire until wounded | correct (verified) |

**Verified:** checkpoint 23's fix. Impact part -> torture point -> narration agree for frost, fire and sparks.

## Logs

[logs/2026-11-29-12-58-48/](logs/2026-11-29-12-58-48/) (`MANIFEST.txt`): `Injury_Engine.log`, `Papyrus.0.log`. No
crash log from this session (newest is 11:58, 1 byte). No loose files to move.

## Findings

| Test | Result | Evidence |
|---|---|---|
| Frost head | **verified** | Impact `NPC Head -> part lips` [Injury_Engine.log:316](logs/2026-11-29-12-58-48/Injury_Engine.log#L316) -> `frost lips` [:319](logs/2026-11-29-12-58-48/Injury_Engine.log#L319) -> "hitting Coralyn's lips" [Papyrus.0.log:1401](logs/2026-11-29-12-58-48/Papyrus.0.log#L1401). Later impacts on the head -> face [:359](logs/2026-11-29-12-58-48/Injury_Engine.log#L359) (`node_share` roll face / lips, as designed). |
| Frost right leg | **verified** | `NPC R Calf -> right leg` [:844](logs/2026-11-29-12-58-48/Injury_Engine.log#L844) -> [Papyrus.0.log:2500](logs/2026-11-29-12-58-48/Papyrus.0.log#L2500). |
| Fire left leg | **verified** | `NPC L Foot` / `L Calf -> left leg` [:2135](logs/2026-11-29-12-58-48/Injury_Engine.log#L2135), [:2185](logs/2026-11-29-12-58-48/Injury_Engine.log#L2185) -> [Papyrus.0.log:3651](logs/2026-11-29-12-58-48/Papyrus.0.log#L3651), [:3703](logs/2026-11-29-12-58-48/Papyrus.0.log#L3703). |
| Sparks head (beam) | **verified**, risk 3 answered | `NPC Head -> face` [:3228](logs/2026-11-29-12-58-48/Injury_Engine.log#L3228) -> `shock face` [:3232](logs/2026-11-29-12-58-48/Injury_Engine.log#L3232). The beam hits the bone clone under APC, not the capsule. |
| Tail ticks after a cast (new, minor) | **open** | Ticks that arrive more than 1 s after the last impact (the `TakeProjectilePart` window) fall back to `part_weights`: `frost right leg` 2 s after head impacts [:610](logs/2026-11-29-12-58-48/Injury_Engine.log#L610), `frost face` [:1253](logs/2026-11-29-12-58-48/Injury_Engine.log#L1253), `fire back` [:1801](logs/2026-11-29-12-58-48/Injury_Engine.log#L1801), `frost right arm` [:2068](logs/2026-11-29-12-58-48/Injury_Engine.log#L2068), `fire face` [:2456](logs/2026-11-29-12-58-48/Injury_Engine.log#L2456), `fire right leg` [:2638](logs/2026-11-29-12-58-48/Injury_Engine.log#L2638). They show in the "again" events as mixed parts: "the last one hitting Coralyn's left arm, left leg, right leg and lips" [Papyrus.0.log:1422](logs/2026-11-29-12-58-48/Papyrus.0.log#L1422), "face, left arm, right arm and lips" [:3683](logs/2026-11-29-12-58-48/Papyrus.0.log#L3683). The DirectNarrations were right; only events carry the stray parts. |

## Results

No code change. The DLL from checkpoint 23 (`SKSE/Plugins/Injury_Engine.dll`, 12:46) stays live.

## Not yet tested (risks)

1. A torture **action** with fire / frost / shock still rolls `part_weights` (no `projectile impact` line for the
   torturer).
2. A sexual part never gets an impact (bone nodes map to core parts), so a free cast reaches nipples / pussy etc.
   only by spilling, or by the face / lips roll on the head. Intended?
3. Damaging projectile spell (Firebolt / Ice Spike) past the minor stage, Lightning Bolt, missed punch / slap
   landing, a start without Precision, creature `nodes`.

## Next

1. Decide on the tail-tick finding: (a) leave it, (b) lengthen the `TakeProjectilePart` window for torture ticks
   (e.g. 3 s), or (c) keep the pair's last impact part until the torture effect on the victim ends.
2. Profile SkyrimNet SexLab, verbose logging on.
3. Start a frost torture action on an NPC: parts should still vary, no impact lines from the torturer.
4. Firebolt or Ice Spike on an NPC until wounded: narrated part = impact part.
5. Bring `Injury_Engine.log` + `Papyrus.0.log` (+ any crash log). Resume from `25-checkpoint.md`.
