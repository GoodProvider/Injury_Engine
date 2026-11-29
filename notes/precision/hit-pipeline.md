# Precision hit pipeline

Source: [ersh1/Precision `main`](https://github.com/ersh1/Precision/tree/main/src) (2.0.6). Line numbers are from 2026-11-29.

## 1. A swing starts a capsule

`PrecisionHandler::ProcessEvent` (`BSAnimationGraphEvent` sink on every active actor,
[PrecisionHandler.cpp:66-140](https://github.com/ersh1/Precision/blob/main/src/PrecisionHandler.cpp#L66)) works like this:

- `Collision_AttackStart` / `Collision_Start` (animator annotations) start the collisions defined for that animation.
- Without annotations, a default collision starts on `weaponSwing`, `weaponLeftSwing`, `preHitFrame`,
  `SoundPlay.WPNSwingUnarmed`, shield bash sounds, `CastOKStart` or `CastOKStop`.
- Nothing starts during a kill move, or when `bAttackCollisionsEnabled` is off or `bDisableMod` is on.

The capsules are defined in `SKSE/Plugins/Precision/Precision_base.toml`. Fists use `NPC R Hand [RHnd]` /
`NPC L Hand [LHnd]` (`DEFAULT_UNARMED`, `AttackStartH2HRight` / `AttackStartH2HLeft`, power combos). Weapons use
the `WEAPON` / `SHIELD` nodes and are sized from the weapon (`fWeaponLengthMult` 1.2, `fWeaponCapsuleRadius` 12,
`fWeaponLengthUnarmedOffset` -10).

Our torture strike chain sends `attackStart` ([StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp)). The attack
animation then fires `weaponSwing` or `SoundPlay.WPNSwingUnarmed`, so torture swings get Precision collisions like
any other swing.

## 2. Vanilla hit detection is switched off for that swing

`AttackHooks::Func1` / `Func2` ([Hooks.cpp:156-172](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L156))
wrap the vanilla "current hit target for weapon swing" lookups (around `CalculateCurrentHitTargetForWeaponSwing`,
`RELOCATION_ID(37674, 38628)`). They return `nullptr` while the attacker `ActorHasAttackCollision`. The sweep perk
entry is zeroed too.

**Result:** if the capsule touches nothing, the swing hits nothing. There is no fallback to the old reach-and-angle
check.

## 3. The target side: cloned ragdolls

Actors within `fActiveActorDistance` (4000 units, about 57 m) **of the player** are "active". Precision adds their
skeleton and ragdoll to the physics world, using cloned collision bodies that follow the animated pose
([Hooks.cpp:396-520](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L396)). A cowering or covering
victim therefore presents a low, folded set of bodies. A punch animation made for a standing target passes above them.

Only actors that have no ragdoll instance (wisps) get a hittable character controller
(`hittableCharControllerGroups`, [Hooks.cpp:450-455](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L450)).
Every other actor can only be hit through its ragdoll bodies.

## 4. Contact filtering

`ContactListener::ContactPointCallback`
([Havok/ContactListener.cpp](https://github.com/ersh1/Precision/blob/main/src/Havok/ContactListener.cpp)) handles
contacts that involve the `kPrecisionAttack` layer (or `kPrecisionRecoil`, which only triggers recoil). It drops a
contact when any of these is true:

| Filter | Lines | Matters for torture? |
|---|---|---|
| The ref was already hit by this attack (`HasHitRef`) | ~321 | One hit per swing, as in vanilla |
| A character controller that is not hittable | 327-337 | Yes. See "ToggleDisableActor" in [api.md](api.md). |
| `bNoPlayerTeammateAttackCollision`: player → teammate, teammate → player, teammate → teammate | 343-376 | **Yes, in or out of combat.** It is on in the user's `settings.ini`. A follower torturing another follower, the player torturing a follower, or a follower torturing the player: every contact is dropped. |
| `bNoNonHostileAttackCollision` while both are in combat and not hostile | ~380 | No (torture runs out of combat) |
| `IsGhost`, jump iframes (`NPC Spine2 [Spn2]`), kill move | 386-432 | Rarely |
| Recoil (attacker recoils off walls or blocking material) | 79-140 | Only for the player or attackers in combat |

A contact that passes is queued as a `PendingHit` (attacker, target, hit and hitting rigid bodies, contact point,
point velocity, attack collision).

## 5. `PendingHit::Run`: main thread, ends in vanilla `DealDamage`

`PrecisionHandler::Update` runs the queued hits
([PrecisionHandler.cpp:208-242](https://github.com/ersh1/Precision/blob/main/src/PrecisionHandler.cpp#L208)).
`UpdateHooks::Nullsub` (a main-loop hook) calls it, so the hits run on the **main thread**. Each hit, in
[PendingHit.cpp](https://github.com/ersh1/Precision/blob/main/src/PendingHit.cpp), goes through these steps:

1. It maps the hit rigid body back from the clone to the original (`GetOriginalFromClone`) and builds a
   `PRECISION_API::PrecisionHitData`: `attacker`, `target`, `hitRigidBody` (original), `hittingRigidBody`, `hitPos`
   (game units), `separatingNormal`, `hitPointVelocity`, and the shape keys.
2. It runs the **pre-hit callbacks**. Any callback can cancel the hit (`bIgnoreHit`) or add damage and stagger
   modifiers.
3. It caches the precise hit position and velocity, the damage and stagger multipliers, the attacker and the hitting
   node, then calls `CalculateCurrentHitTargetForWeaponSwing` for vanilla bookkeeping.
4. For an actor target, it caches the **last hit node** (`GetNiObjectFromCollidable(hitRigidBody)`) and calls
   **`DealDamage(attacker, target, nullptr, leftHand)` = `RELOCATION_ID(37673, 38627)`**
   ([Offsets.h:56-57](https://github.com/ersh1/Precision/blob/main/src/Offsets.h#L56)).
   - This is the vanilla melee hit handler. Our `ProcessHitData` call hook is in it, at SE +0x3C0 / AE +0x4A8
     ([Hooks.cpp:458](../../SKSE_Source/src/Hooks.cpp#L458)). So torture punches are still classified, turned into
     torture points and zeroed under Precision.
   - The vanilla `TESHitEvent` follows from the same handler, so our hit sink and `StrikeChain::NoteMeleeHit`
     ([Classifier.cpp:746](../../SKSE_Source/src/Classifier.cpp#L746)) see Precision hits too.
5. It sends the graph event `Precision_HitF` / `HitB` / `HitL` / `HitR` to the target, from the hit velocity against
   the target's heading (dot product above 0.707 = from behind).
6. It applies the hit impulse (active ragdoll), unless the target is ragdolled and alive.
7. It runs the **post-hit callbacks** with `PrecisionHitData` and a `RE::HitData`. That `HitData` is populated only
   when at least one post-hit callback is registered.

`HitData_Populate1` / `2` are hooked
([Hooks.cpp:184-194](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L184)). Any `HitData` built during
the hit carries Precision's exact `hitPosition` / `hitDirection` instead of the vanilla estimate. Our
`ProcessHitData` hook gets that `HitData`.

## 6. Pitch: aiming at the target

`UpdateHooks::Character_ModifyAnimationUpdateData`
([Hooks.cpp:55-90](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L55)) writes the graph float
**`Collision_PitchMult`**, in degrees, negative = down. The value is
`atan2(dz, dxy)` from the attacker's torso to the target's torso. Precision's Nemesis patch adds this variable to the
behavior graphs and uses it to bend the upper body during attacks.

- It is written only when `ShouldSetPitchModifier` is true (`meleeAttackState > kDraw`, or a non-self spell or staff
  being cast) **and** the actor has a `currentCombatTarget` **and** the graph has the variable.
- When `ShouldSetPitchModifier` is false, the variable is reset to 0.
- When the actor is attacking but has no combat target, the variable is **left as it is**. Precision does not
  overwrite it, so another plugin can set it.

Torture runs out of combat, so the torturer never gets a pitch from Precision. Vanilla `SetLooking` is a separate
system that this hook does not read.
