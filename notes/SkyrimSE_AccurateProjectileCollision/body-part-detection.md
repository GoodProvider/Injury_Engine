# Body part detection for projectile hits

Status: **implemented, untested** (2026-11-29, `PrecisionBridge.cpp` `NoteImpact` / `TakeProjectilePart`); arrows read it from the weapon path (`consume`), 2026-11-29. Differences
from the design below: the stash is not used up (1 s after the last impact, for bolts and concentration alike), spell
ticks read it in `HandleHealthDamage` (not `OnDamage`), the "arrow shortcut" (step 3) and the nearest-bone fallback
without APC were not built. Open questions 2 (beams), 3 and 4 wait for the in-game log pass. This extends the melee design in
[../precision/body-part-detection.md](../precision/body-part-detection.md) (which says "arrows would need the
projectile's impact node ... a separate topic"). Read that note first: the bone → part mapping (`body.json` `nodes`),
the stash and `OnDamage(..., preferredPart)` are shared, and this note only adds the projectile side.

## Why the impact, not a Precision callback

APC makes projectiles collide with Precision's clone bodies, but the hit is processed by vanilla code. No Precision
callback sees it ([how-it-works.md](how-it-works.md)). The struck body is only known where vanilla records the
impact:

```cpp
// RE::Projectile (CommonLib), vfunc 0xBD on SE / AE (SKYRIM_REL_VR_VIRTUAL: VR index differs)
// CommonLib says void, but the game returns the new ImpactData* and the caller writes to it: a hook MUST return it
// (a void thunk crashed on the first arrow, 2026-11-29; KNOWLEDGEBASE)
ImpactData* AddImpact(TESObjectREFR* a_ref, const NiPoint3& a_targetLoc, const NiPoint3& a_velocity,
                      hkpCollidable* a_collidable, std::int32_t a_layer, std::uint32_t a_material);

// and its record, Projectile::GetProjectileRuntimeData().impacts (BSSimpleList<ImpactData*>)
struct ImpactData {
    NiPoint3                      desiredTargetLoc;   // contact point
    NiPoint3                      negativeVelocity;   // direction: front / back
    ObjectRefHandle               collidee;           // the victim
    NiPointer<bhkCollisionObject> colObj;             // the struck body (a Precision clone under APC)
    ...
    NiNode*                       damageRootNode;     // vanilla body-part root (coarse: torso / head)
};
```

## Design

### 1. Hook `AddImpact` on the projectile classes

In `Hooks.cpp`, `write_vfunc(0xBD)` on `VTABLE_ArrowProjectile`, `VTABLE_MissileProjectile`,
`VTABLE_FlameProjectile`, `VTABLE_ConeProjectile` and `VTABLE_BeamProjectile`. Skip VR, as we do for the other
offset-based hooks. The thunk calls the original first, then:

1. Continue only when `a_ref` is an `Actor` and the projectile's `shooter` is an actor. Cheap checks first:
   `AddImpact` also runs for walls and the ground.
2. `node = GetNiObjectFromCollidable(a_collidable)` (`RELOCATION_ID(76160, 77988)`, the same helper the melee design
   uses).
3. If Precision is present: `if (auto o = precision->GetOriginalFromClone(victim->GetHandle(), node)) node = o;`.
   It returns nullptr when the node is not a clone, which is always the case without APC. Clones probably keep the
   bone names, but the original is the safe choice.
4. Walk `node->parent` up to the first name the victim's group maps (same `nodes` lookup as melee).
5. Stash `{victim, shooter, part, frontBack, kind = arrow | spell, spell form, time}` in the same pair-keyed map the
   melee bridge uses.

Without APC, the collidable is the character controller, so no bone matches and nothing is stashed: random as
today. An optional extra for those users: the nearest bone to `a_targetLoc` (a capsule-surface point, so rough).

### 2. Consume it

| Hit | Where the stash is taken | Window |
|---|---|---|
| Arrow / bolt | `ProcessHitData` and `HandleHealthDamage`, which the arrow passes through right after the impact | 100 ms, used once |
| Spell bolt (fire bolt, ice spike) | The first Health tick of that spell on the victim in `OnDamage` (`MagicScope` knows the effect and the caster) | ~1 s, used once |
| Concentration (flames, frostbite) | Every tick: each new impact refreshes the stash | Kept while impacts arrive (~0.3 s) |
| Torture spells (MGEF 0x813–0x815) | **Free casts only** (2026-11-29). A cast by a running strike chain is not stashed (`StrikeChain::IsStriking(shooter)`): the chain always aims at Spine2, so it keeps `part_weights`. A free cast (the player aiming Torture Frostbite) is stashed and the effect hook aims every tick at it. | — |

`OnDamage(..., preferredPart)` follows the melee note's rules: use the part only when it is active, weighted above 0
for this source and not full. Otherwise fall back to `PickPart`, and spill to other parts when it fills.

### 3. Arrow shortcut without a new hook (check first)

An arrow already reaches `ProcessHitData` with a `HitData`. Two fields might be enough on their own:

- `HitData.sourceRef`: if this is the arrow projectile ref, its `impacts` list holds the `ImpactData` above. No vfunc
  hook is needed for arrows.
- `HitData.hitPosition`: under APC, the contact on the bone. The nearest bone in the victim's 3D to this point gives
  the part.

Neither is verified. Log both for an arrow hit (verbose) before choosing. Spells still need the `AddImpact` hook,
because their damage comes from effect ticks with no `HitData`.

### 4. Front / back and sexual parts

Torso hits: `dot(normalize(-negativeVelocity.xy), victimForward)` gives front or back, as in the melee note. The
sexual parts follow the melee note's `sexual_share` roll. A projectile adds nothing new there.

### 5. Logging

Verbose: `projectile impact <victim> by <shooter> (<arrow|spell> <form>): node '<name>'[ clone] -> part <part>`.
Without APC, log `capsule` instead of a node, so a play-test log shows at once whether APC is active.

## Open questions

1. Is `AddImpact` called on the main thread for every projectile type? Projectile updates are main-thread in
   practice, but lock the stash anyway: `OnDamage` takes `g_lock`.
2. Does a beam (Sparks, Lightning Bolt) call `AddImpact` with the struck body under APC, or with the capsule?
3. `HitData.sourceRef` for arrows: projectile or null (step 3)?
4. Bone names on creature ragdolls: shared with the melee note. Fill them in from the verbose log.
5. Multi-impact projectiles (an explosion's splash, a ricochet): use the **first** actor impact per (victim,
   shooter) and ignore explosion hits (`HitData` kExplosion), which have no bone.
