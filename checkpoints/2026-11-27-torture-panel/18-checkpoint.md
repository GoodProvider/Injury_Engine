# Torture panel checkpoint 18 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–17 and
review-02 is still uncommitted in the same tree.

## Goal

Implement what the user agreed to after checkpoints 16/17: (a) aim torture swings down with Precision's
`Collision_PitchMult`, (b) land missed punch / slap swings directly, (c) Precision body-part detection. Plus the
user's **body-part graph**: when a part is full, spill to the nearest part in the graph that is not full.

User decisions (this session):
- The graph applies to real damage **and** torture.
- Links are two-way; nearest open part by link count; at equal distance the side the attack started on wins
  (right arm full, back full → right leg before the left limbs).
- Nipples and ass hole hang under the body; lungs stay out of the graph.
- Order (a) → (b) → graph → (c); projectile body parts are not in this round.

## Logs

None needed (code work). No loose files were in `logs/`, so no snapshot folder was made. The last snapshot is still
[logs/2026-11-29-09-15-15/](logs/2026-11-29-09-15-15/).

## Results

| Part | Change |
|---|---|
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) | (a) `AimPrecision` / `WritePitch`: degrees from the torturer's Spine2 to the victim's chest (pelvis when low), written on each swing and on every walk tick while the swing is open, 0 on stop; skipped when the graph lacks the variable. `SetLooking` kept. (b) `missStreak` (a step in does not reset it); `NoteSwingEnd` returns "land" for a punch / slap that missed 2+ in a row within reach; `LandMissedSwing` → `ClassifyMelee` (right-hand weapon) → `Direct{melee}` → `Flush`: `MarkQuiet`, `NoteCalm`, `OnDamage(..., physicalMelee true)`. No hit sound yet. |
| [InjuryConfig.h](../../SKSE_Source/include/InjuryConfig.h) / [.cpp](../../SKSE_Source/src/InjuryConfig.cpp) | `Body::hasGraph`, `dist` (BFS over `links`), `side` (explicit, else a `left ` / `right ` name), `nodes` / `facing` / `nodeShare`; `LoadLinks` warns on bad links and unlinked parts. |
| [InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) | `NearestOpen` (distance → same side → prefer → weighted), `SideOf`, `SpillPart` (real damage: replaces both `PickPart` calls in the `OnDamage` loop). `TortureHit` with a graph aims at any reached part (or the requested / Precision part) and spills when it is full or not reached; `side` in/out carries the side through `points_per_hit`. `OnDamage(..., preferredPart = -1)` (new last arg). `Hit()` takes a Precision part within 0.5 s. New public `PartForNode`. |
| [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) / [.h](../../SKSE_Source/include/PrecisionBridge.h), [PrecisionAPI.h](../../SKSE_Source/include/PrecisionAPI.h) | V4 API, pre-hit callback → node (`GetNiObjectFromCollidable` 76160 / 77988, `GetOriginalFromClone`) → `PartForNode` → stash per (victim, attacker). Header vendored (the file invites copying; one change: `GetModuleHandleW`). Not on VR. |
| [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) | `ProcessHitData` (torture melee) and `HandleHealthDamage` (real melee) pass `TakePart(..., 0.1)`. |
| [plugin.cpp](../../SKSE_Source/src/plugin.cpp) | `PrecisionBridge::Init` at kDataLoaded, `Reset` on kPreLoadGame / kNewGame. |
| `injuries/<group>/body.json` (all 19) | `links` for every group; `nodes` (+ `facing` / `node_share` on the sexual parts) for humanoid, humanoid_undead, humanoid_vampire, humanoid_werewolf. |
| Docs | CLAUDE.md (part pick, torture landing, strike chain, new Precision paragraph), `injuries/guide.md` (`side`, `nodes`, `facing`, `node_share`, `links`), KNOWLEDGEBASE (new Precision entry), README (optional Precision, spill sentence, header credit), CHANGELOG / CHANGELOG-player, `notes/precision/*` status. |

Build: `make dll` succeeded (first try failed on `GetModuleHandle` taking `wchar_t`; fixed). Deployed
`SKSE/Plugins/Injury_Engine.dll` 2026-11-29 10:10. No Papyrus or ESP change.

## Not yet tested (risks)

1. Nothing of this round has run in game.
2. (a) Precision may write `Collision_PitchMult` after us within the same frame; then the pitch still won't stick.
   Look for `pitch -> ` lines and Precision's debug draw.
3. (b) Landed misses have no sound or visible contact. If real hits stop being the normal case, raise the gate.
4. Graph: torture distribution changes — a full part's share now goes to its neighbours, not across the body.
   Check that sexual parts (linked to back) don't fill up much faster once the back is full.
5. (c) Callback thread, the parent walk depth (8), werewolf / Vampire Lord bone names, and whether
   `GetOriginalFromClone` returns null for an already-original body (handled: we keep the input) are unverified.
   No `nodes` for creatures yet.
6. `External_Torture` with a named part on a graph group: a full or unreached part now spills (was: landed there).
7. Checkpoint 15/16 risks still open.

## Next

1. In game, verbose logging on, Precision installed:
   - Punch torture on a cowering victim: `pitch -> -NN deg`, swings land; after 2 misses
     `swing N missed (streak S), landing punching directly`. Repeat between two followers.
   - Whip to collapse: lashes and stages as before; `precision hit ... -> part ...` lines on lashes that connect.
   - A long torture: `spill ...: X full -> Y (dist 1, same side|any)`, narration names the spilled part.
   - Real melee on a tortured NPC: torture replaced first, spill lines follow the graph.
   - Hit an NPC in the head: `node 'NPC Head [Head]' -> part face`.
   - Start once without Precision: `precision: Precision.dll not found`, nothing else changes.
2. Bring `Injury_Engine.log` + `Papyrus.0.log`; also a werewolf / creature hit to fill creature `nodes`.
3. Then projectile body parts (notes/SkyrimSE_AccurateProjectileCollision/body-part-detection.md), sharing `PartForNode`.
4. Resume from `19-checkpoint.md`.
