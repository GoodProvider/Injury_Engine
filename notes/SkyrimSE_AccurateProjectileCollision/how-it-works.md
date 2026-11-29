# How Accurate Projectile Collision works

APC is about 300 lines of logic. Paths below are relative to
[extern/SkyrimSE_AccurateProjectileCollision/](../../extern/SkyrimSE_AccurateProjectileCollision/).

## Startup

| Step | Where | What |
|---|---|---|
| Plugin load | [src/Plugin.cpp:38-67](../../extern/SkyrimSE_AccurateProjectileCollision/src/Plugin.cpp#L38) | Reads `AccurateProjectileCollision.ini` and registers a messaging listener |
| `kDataLoaded` | [src/Initialization.hpp:26-34](../../extern/SkyrimSE_AccurateProjectileCollision/src/Initialization.hpp#L26) | Loads forms. The list is empty ([src/DataHandler.hpp:27](../../extern/SkyrimSE_AccurateProjectileCollision/src/DataHandler.hpp#L27)). |
| First `kPostLoadGame` / `kNewGame` | [src/Initialization.hpp:36-49](../../extern/SkyrimSE_AccurateProjectileCollision/src/Initialization.hpp#L36) | Aborts on VR. Requests the Precision API, then registers the callbacks. This runs once (`postLoaded`). |
| API request | [src/Initialization.hpp:66-94](../../extern/SkyrimSE_AccurateProjectileCollision/src/Initialization.hpp#L66) | Reads `Precision.dll`'s file version (must be 2.0.4 or newer), then `RequestPluginAPI(V4)`. If either fails, it shows a Yes / No box offering to close the game and open the download page. |
| Registration | [src/Hooks.hpp:18-27](../../extern/SkyrimSE_AccurateProjectileCollision/src/Hooks.hpp#L18) | `AddCollisionFilterComparisonCallback` + `AddPrecisionLayerSetupCallback` |

Settings ([dist/SKSE/Plugins/AccurateProjectileCollision.ini](../../extern/SkyrimSE_AccurateProjectileCollision/dist/SKSE/Plugins/AccurateProjectileCollision.ini)):
`iVerboseMode` (0–2), `bEnableArrow`, `bEnableSpell` (both on by default).

[src/Events.cpp](../../extern/SkyrimSE_AccurateProjectileCollision/src/Events.cpp) has a `TESLoadGameEvent` sink
that stamps `lastLoadPoint`, but nothing calls `LoadEvents()` and nothing reads the stamp. It is dead code.

## Callback 1: layers that collide with Precision's ragdoll clones

[src/Core/Main.hpp:49-66](../../extern/SkyrimSE_AccurateProjectileCollision/src/Core/Main.hpp#L49)

Precision keeps cloned ragdoll bodies on its own **Body** layer. They follow the animated pose of every "active"
actor, which means every actor within `fActiveActorDistance` (4000 units) of the player
([../precision/hit-pipeline.md](../precision/hit-pipeline.md) §3). By default only Precision's attack capsules
collide with them. APC returns `precisionLayerType = Body` and adds these layers:

| Setting | Layers added |
|---|---|
| `bEnableArrow` | `kProjectile` (arrows, bolts), `kConeProjectile` |
| `bEnableSpell` | `kSpell` |

## Callback 2: projectiles stop hitting the capsule

[src/Core/Main.hpp:13-47](../../extern/SkyrimSE_AccurateProjectileCollision/src/Core/Main.hpp#L13)

The callback runs for every Havok filter comparison (two `filterInfo` words: layer in bits 0–6, collision group in
bits 16–31). It returns `Ignore` (never collide) only when all of these hold:

1. One side is on `kCharController`.
2. The other side is `kProjectile` (arrows enabled), or `kSpell` / `kConeProjectile` (spells enabled).
3. The controller's collision group belongs to a Precision-active actor (`IsActorActiveCollisionGroup`).
4. That controller is not hittable (`IsCharacterControllerHittableCollisionGroup`). Precision marks only actors
   with no ragdoll, such as wisps, as hittable.

In every other case the result is `Continue` and vanilla decides. The effect:

- Near the player: a projectile passes through the capsule and can only hit the ragdoll clones.
- Beyond 4000 units, and for actors with no ragdoll: the vanilla capsule, as before.

## Quirks

- **Cone layer mismatch.** `kConeProjectile` is added to the Body layer under `bEnableArrow` (line 57), but it is
  cut from the capsule under `bEnableSpell` (line 27, line 34). With `bEnableArrow = false` and `bEnableSpell = true`,
  cone projectiles hit neither the capsule nor the ragdoll of an active actor. Which vanilla spells use the cone
  layer is not checked here; shouts such as Unrelenting Force are the known users.
- **No beam handling.** Beam spells (Lightning Bolt, Sparks) raycast. Whether the ray tests the `kSpell` filter
  against the clones was not checked in APC's source, and APC does not mention beams.
- **Hits are fully vanilla.** APC never sees the impact. There are no events, no `Precision_Hit*` graph events and
  no hit callbacks. Damage, `TESHitEvent`, `HitData` and magic application all run the vanilla way, just with a
  different collidable.
- **Precision's teammate filter does not apply.** `bNoPlayerTeammateAttackCollision` filters contacts on
  Precision's *attack* layer, not projectiles. A follower can still shoot another follower under APC.
