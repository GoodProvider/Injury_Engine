# Body part detection from Precision hits

Status: **implemented 2026-11-29, untested in game** (`SKSE_Source/src/PrecisionBridge.cpp`, `InjuryEngine::PartForNode`,
body.json part `nodes` / `facing` / `node_share`). Differences from the design below: front / back comes from the
attacker's position against the victim's heading (not `hitPointVelocity`); small parts use a per-part `node_share`
instead of a body-level `sexual_share`; a full or unreached struck part spills through the body.json `links` graph.

## What happens today

- Real damage: `InjuryEngine::OnDamage` picks a weighted random part with `PickPart`
  ([InjuryEngine.cpp:862](../../SKSE_Source/src/InjuryEngine.cpp#L862)). The weights are the body's (or the source's
  `part_weights`); tortured parts are preferred, then the next part once one is full.
- Torture: the type lands by its JSON `part_weights`, also at random.
- Parts per race group: `injuries/<group>/body.json`. Humanoid has face, left arm, right arm, back, left leg,
  right leg, the sexual parts (nipples, pussy, penis, lips, ass hole; setting `include_sexual_parts`) and the internal
  part lungs.

So a punch that visibly hits the face can be narrated as landing on a leg (the 2026-11-29 snapshot has
`punching right leg`, `left leg`, ...).

## What Precision can tell us

A Precision melee hit carries the exact rigid body that was struck (`PrecisionHitData::hitRigidBody`, already mapped
from the clone back to the original). That body belongs to one skeleton bone:

```cpp
// Precision's own helper, Offsets.h:149-150
using tGetNiObjectFromCollidable = RE::NiAVObject* (*)(const RE::hkpCollidable*);
REL::Relocation<tGetNiObjectFromCollidable> GetNiObjectFromCollidable{ RELOCATION_ID(76160, 77988) };

RE::NiAVObject* node = GetNiObjectFromCollidable(hitRigidBody->GetCollidable());
// node->name: "NPC Head [Head]", "NPC L Forearm [LLar]", "NPC Spine2 [Spn2]", "NPC Pelvis [Pelv]", "NPC R Calf [RClf]", ...
```

`CommonLib` alternative without a relocation: `hitRigidBody->GetUserData()` → `bhkRigidBody` → its `bhkNiCollisionObject`
`sceneObject`. Precision itself uses the relocation; use the same one for both SE and AE. VR: our `ProcessHitData` hook
is skipped there anyway.

Besides the bone, the callback has `hitPos`, `separatingNormal` and `hitPointVelocity`. Precision uses the velocity
against the target's heading to send `Precision_HitF` / `B` / `L` / `R`. We can do the same to tell front from back
on the torso.

## Design

### 1. Get the API, register a pre-hit callback

New `PrecisionBridge.cpp` / `.h` (SKSE plugin):

- At `kDataLoaded`: `RequestPluginAPI(V4)`. If it is not null, `AddPreHitCallback(SKSE::GetPluginHandle(), OnPreHit)`.
  Log either way.
- `OnPreHit(const PrecisionHitData& d)`:
  1. Only when `d.target` is an `Actor` we would classify (any victim; cheap checks first).
  2. `node = GetNiObjectFromCollidable(&d.hitRigidBody->collidable)`, then walk `node->parent` up to the first name
     the victim's group maps (some hit bodies are on helper nodes).
  3. Map the bone to a part index (step 2), and for torso bones choose front or back with
     `dot(normalize(hitPointVelocity.xy), victimForward) > 0.707` → hit from behind.
  4. Stash `{victim, attacker, part, frontBack, time}` in a small map (`g_precisionPart`, mutex).
  5. Return `{}` (never cancel, no modifiers).

### 2. Bone → part, data-driven per race group

Add an optional `nodes` list to each part in `body.json` (matched as case-insensitive prefixes of the node name, so
`"NPC L Forearm"` matches `NPC L Forearm [LLar]` and `NPC L ForearmTwist1 [LLt1]`). Proposed humanoid mapping:

| Part | `nodes` |
|---|---|
| face | `NPC Head`, `NPC Neck` |
| left arm | `NPC L Clavicle`, `NPC L UpperArm`, `NPC L Forearm`, `NPC L Hand`, `NPC L Finger` |
| right arm | the same with `R` |
| back | `NPC Spine`, `NPC Spine1`, `NPC Spine2`, `NPC Pelvis` (when hit from behind or the side) |
| left leg | `NPC L Thigh`, `NPC L Calf`, `NPC L Foot`, `NPC L Toe` |
| right leg | the same with `R` |
| sexual parts (only when the setting is on and the part is active) | nipples: `NPC Spine2` from the front; pussy / penis: `NPC Pelvis` / `NPC Genitals` from the front; ass hole: `NPC Pelvis` from behind (low chance, see below); lips: `NPC Head` from the front (low chance) |

Rules:
- The torso from the front has no core part of its own (the humanoid body has "back" only). A front torso hit goes to
  `back` (the core torso part). When sexual parts are on, a small roll from a new `body.json` key such as
  `"precision": {"sexual_share": 0.25}` moves it to the matching sexual part. The sexual parts must not suddenly take
  every chest hit.
- A bone no part lists → no preferred part (random as today).
- Creature groups (`quadruped`, `dragon`, ...) list their own skeleton names (`Canine_...`, `NPC Head` on many
  creatures, `Dragon ...`). Fill these in from the debug log (step 5), not by guessing.
- Add a `body.json` loader in `InjuryConfig` and document it in `injuries/guide.md`.

### 3. Use the part when the hit lands

Precision calls `DealDamage` right after the pre-hit callbacks, in the same call stack on the main thread
([hit-pipeline.md](hit-pipeline.md) step 5). Our `ProcessHitData` hook is inside `DealDamage`:

- `ProcessHitData` (torture punch, slap, padded whip) and `HandleHealthDamage` / `ModActorValue` (real melee) call
  `PrecisionBridge::TakePart(victim, attacker)`. It returns the stashed part when one exists for the pair and is
  under 100 ms old, and erases it, so each stash is used once.
- `InjuryEngine::OnDamage(..., preferredPart = -1)`: a new optional argument. `PickPart` / the torture landing use it
  when the part is active, weighted above 0 for this source, and not full (`PartFullReal` / torture cap). Otherwise
  they fall back to today's random choice. The attack still spills over to other parts once that part is full.
- Torture whip: the padded whip's weapon hit goes through `ProcessHitData` (the `source == -1` branch). Stash the
  part there for the pair. `OnLash` → `Hit(victim, "whipping")` takes it when it comes within about 0.5 s; this
  needs a `preferredPart` path in `Hit` as well.

### 4. Without Precision

The bridge stays idle and everything is random as today. An optional later step: the nearest bone to
`HitData.hitPosition` in `ProcessHitData` / the hit sink. The vanilla `hitPosition` is only an estimate, so it is
worth less, but it would work for every user.

Not covered: spells and projectiles. Precision is melee only; arrows would need the projectile's impact node
(`Projectile::GetRuntimeData().impacts`), which is a separate topic.

### 5. Logging

Verbose: `precision hit <victim> by <attacker>: node '<name>' -> part <part> (front|back|side)`. A short play test
against several races then fills in the creature `nodes` lists.

## Open questions

1. Node names on creature ragdolls and on UBE / custom skeletons: `races.json` groups give a body, but the bone
   names must be checked in game.
2. Callback order: other mods' pre-hit callbacks may cancel the hit after ours (`bIgnoreHit`). Then the stash is
   never used. The 100 ms age limit drops it.
3. A sweep attack can hit several actors in one frame. The stash is keyed per (victim, attacker), so each victim
   gets its own part.
4. Narration already uses the part (`HitText` regions), so a correct part gives correct prose with no text changes.
