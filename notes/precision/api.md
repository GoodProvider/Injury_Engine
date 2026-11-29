# Precision API

Header: [src/PrecisionAPI.h](https://github.com/ersh1/Precision/blob/main/src/PrecisionAPI.h) (namespace
`PRECISION_API`, plugin name `"Precision"`). It is meant to be copied into a mod's source unchanged. It depends on
CommonLib `RE::` types, `SKSE::PluginHandle`, `REX::W32` and `std::function`. Our MinLL / CommonLibVR 4.39.5 fork has
`REX::W32`. Copy it to `SKSE_Source/include/PrecisionAPI.h` with an attribution line.

## Getting the interface

```cpp
auto* api = static_cast<PRECISION_API::IVPrecision4*>(
    PRECISION_API::RequestPluginAPI(PRECISION_API::InterfaceVersion::V4));  // nullptr without Precision.dll
```

- `RequestPluginAPI` calls `GetModuleHandle("Precision.dll")` and then `GetProcAddress("RequestPluginAPI")`. It
  returns `nullptr` when Precision is not installed, which is the normal case for many users. Every use must handle
  that.
- The header recommends requesting the API **when it is needed** and caching the pointer, because
  `kMessage_PostLoad` "seems to be unreliable". Our choice: request it once at `kDataLoaded` (Precision has loaded by
  then) and log `Precision API: V4 found` / `not found`. Retry lazily if it is still null on first use.
- Callbacks are registered with our own `SKSE::PluginHandle` (`SKSE::GetPluginHandle()`), one per callback kind per
  plugin (otherwise `AlreadyRegistered`).

## Interfaces

| Version | Method | Use for Injury_Engine |
|---|---|---|
| V1 | `AddPreHitCallback(handle, PreHitCallback)` → `PreHitCallbackReturn{bIgnoreHit, modifiers}` | **Body part detection** ([body-part-detection.md](body-part-detection.md)). Runs before `DealDamage`, on the main thread. |
| V1 | `AddPostHitCallback(handle, PostHitCallback)` (`PrecisionHitData`, `RE::HitData`) | Too late for part choice: `DealDamage` and our `OnDamage` already ran. Usable for logging or checks. |
| V1 | `AddPrePhysicsStepCallback`, `AddCollisionFilterComparisonCallback` | Not needed. The filter comparison runs hundreds of times a frame. |
| V1 | `GetAttackCollisionCapsuleLength(actor, type)` | Possible: the torturer's real fist or whip reach, instead of our fixed `StrikeReach` 80 / 95. The header warns it is "a bit complex", so not every frame. |
| V2 | Weapon ↔ weapon / weapon ↔ projectile callbacks | No |
| V2 | `ApplyHitImpulse` (deprecated) | No |
| V3 | Collision filter setup callback, contact listener callback | No (the contact callback sees raw Havok contacts before Precision's filters) |
| V3 | `IsActorActive(actor)` | Yes: "does Precision decide hits for this victim?" (it has a Precision ragdoll in the world) |
| V3 | `IsActorCharacterControllerHittable(actor)` | Diagnostics |
| V3 | `ToggleDisableActor(actor, disable)` | **Trap. Do not use on a victim** (see below). |
| V4 | `AddPrecisionLayerSetupCallback` | No |
| V4 | `GetOriginalFromClone(actor, node / rigid body)` | Not needed for pre-hit, where `hitRigidBody` is already the original. Needed when handling raw contacts. |
| V4 | `ApplyHitImpulse2` | Possible flavour: a visible jolt on a torture hit we land ourselves |

`PrecisionHitData` holds `attacker`, `target` (`TESObjectREFR*`), `hitRigidBody` (original, not the clone),
`hittingRigidBody` (the attacker's capsule), `hitPos` (game units), `separatingNormal`, `hitPointVelocity`,
`hitBodyShapeKey` and `hittingBodyShapeKey`.

## Threading and re-entrancy

- `PendingHit::Run` runs on the main thread (`PrecisionHandler::Update` from a main-loop nullsub hook). Pre-hit
  callback, `DealDamage` (our `ProcessHitData` hook), `HandleHealthDamage` and post-hit callback all run **in one
  call stack**. A value stashed in the pre-hit callback can be read by our hook without locks across threads. We
  still lock, because `OnDamage` takes `g_lock`.
- Keep the pre-hit callback short and free of game-state writes. Return `{}`, so the hit is not cancelled and has no
  modifiers.
- Never call `SKSE::GetTaskInterface()->AddTask` and wait on it from inside a callback.

## The `ToggleDisableActor` trap

`ToggleDisableActor(victim, true)` puts the handle into `disabledActors`. In the next update Precision removes the
actor's skeleton and ragdoll from the world
([Hooks.cpp:418-423](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L418)). It might look like this
gives the victim back to vanilla hit detection. It does not:

- The victim's character controller does **not** become hittable. `hittableCharControllerGroups` is filled only for
  actors that have no ragdoll instance at all (wisps,
  [Hooks.cpp:450-455](https://github.com/ersh1/Precision/blob/main/src/Hooks.cpp#L450)). The contact listener drops
  contacts with any other controller
  ([ContactListener.cpp:327-337](https://github.com/ersh1/Precision/blob/main/src/Havok/ContactListener.cpp#L327)).
- The attacker still has its Precision attack collision, so vanilla target detection stays suppressed (Func1 / Func2).

Result: the victim cannot be hit by any Precision melee swing. Disabling the **attacker** does not help either: the
attacker's own attack collisions do not check `IsActorDisabled`; only the skeleton add / remove code does.
