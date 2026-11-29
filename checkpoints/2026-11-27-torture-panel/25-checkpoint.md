# Torture panel checkpoint 25 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–24 and
review-02 is still uncommitted in the same tree.

## Goal

Close the two open items of checkpoint 24 with the user's decisions:

| Item | User decision |
|---|---|
| Tail ticks of a free Torture spell cast landed on random parts (more than 1 s after the last impact) | 3 s window for torture spell ticks |
| A free cast never lands on a sexual part directly | "spill to parts that are subparts of a larger target before connected parts": back -> nipples before back -> arm, face -> lips before face -> back |

## Logs

No game session since checkpoint 24. No loose files in `logs/`; no new snapshot. Last snapshot:
[logs/2026-11-29-12-58-48/](logs/2026-11-29-12-58-48/).

## Results (built, not yet tested in game)

- **Tail ticks:** [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) `kTortureProjectileAge = 3.0`, used only by the Torture
  effect hook (`ModifyEffectActorValue`). Arrows and real spell ticks keep `kPrecisionProjectileAge` 1 s. A new impact
  still overwrites the stash, so re-aiming moves the part at once.
- **Subparts first:** new body.json part key `within` (the larger part a small part sits on).
  - [InjuryConfig.h](../../SKSE_Source/include/InjuryConfig.h) `Body::within` (-1 none).
  - [InjuryConfig.cpp](../../SKSE_Source/src/InjuryConfig.cpp) `ReadBodyJson` resolves names (warns on unknown / self /
    lungs); `LoadLinks` always adds the `part <-> within` link (a group with `within` and no `links` gets a graph);
    a duplicate link no longer counts twice in the `part graph: N links` line.
  - [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) `NearestOpen`: at the nearest distance, parts whose
    `within` is the full part win first, then side, then tortured, then weighted. Covers the real spill (`SpillPart`)
    and the torture aimed-part spill. Spill log reason `subpart`.
  - `within` set on every sexual part in humanoid, humanoid_undead, humanoid_vampire, humanoid_werewolf (body parts
    -> `back`, lips -> `face` / werewolf `muzzle`) and insectoid (nipples -> `thorax`, pussy / penis / ass hole ->
    `abdomen`, lips -> `head`). All body.json files parse.
  - Sexual parts off: they are not `open`, so the spill is unchanged.
- Docs: `injuries/guide.md` (Groups, `within`), CLAUDE.md (spill rule, 3 s torture window), CHANGELOG.md,
  CHANGELOG-player.md.
- `make dll` OK -> `SKSE/Plugins/Injury_Engine.dll` 13:08. No Papyrus / ESP change.

## Not yet tested (risks)

1. Both changes above.
2. Carried from 24: a torture **action** with fire / frost / shock still rolls `part_weights`; damaging projectile
   spell (Firebolt / Ice Spike) past minor, Lightning Bolt, missed punch / slap landing, a start without Precision,
   creature `nodes`.
3. A sexual part is still never the *impact* part except lips via the head roll and nipples / pussy / penis / ass
   hole via their `node_share` rolls on Spine2 / Pelvis (front / back); `within` only changes the spill.

## Next

1. Deploy check: `SKSE/Plugins/Injury_Engine.dll` 13:08, no stale copy in MO2 overwrite. Profile SkyrimNet SexLab,
   verbose logging on, setting "include sexual parts" on.
2. Load: `Injury_Engine.log` has `part graph: N links` for each group and no `within ... skipped` warning.
3. Tail ticks: free Torture Frostbite at an NPC's leg, hold ~3 s, release. Every `frost <part>` line after the
   release stays on the leg; the "again" event lists one part.
4. Subparts: keep torturing the back (whip or Torture spell) until full: the spill line reads `back full -> nipples`
   (or pussy / penis / ass hole) `(dist 1, subpart)` before any arm / leg / face. Aim at the face until full:
   `face full -> lips (dist 1, subpart)` before `back`.
5. Real damage: sword on an NPC's back until the back's real cap is full: spill `subpart` first.
6. Sexual parts off: back full spills to an arm / leg / face as before.
7. Carried: frost torture action (parts vary, no torturer impact lines); Firebolt / Ice Spike until wounded.
8. Bring `Injury_Engine.log` + `Papyrus.0.log` (+ any crash log). Resume from `26-checkpoint.md`.
