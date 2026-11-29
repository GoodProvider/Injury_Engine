# Accurate Projectile Collision notes

[Accurate Projectile Collision](https://www.nexusmods.com/skyrimspecialedition/mods/188551) (APC) by Ersh and Seb263
makes arrows and spell projectiles collide with **Precision's ragdoll bodies** instead of the actor's character
controller capsule. An arrow then hits the bone it visibly touches, and a shot that passes between the legs or over a
crouched actor's shoulder misses. These notes cover what that means for Injury_Engine and how it can tell us
**which body part a projectile hit**.

| | |
|---|---|
| Source | [extern/SkyrimSE_AccurateProjectileCollision/](../../extern/SkyrimSE_AccurateProjectileCollision/) (version 2.0.1, commit `9287648`, xmake, CommonLibSSE-NG) |
| Installed | **No.** It is not in MO2 `mods/` or in overwrite (checked 2026-11-29). Precision 2.0.6 is installed. |
| Requires | Precision 2.0.4+ (API V4), SE / AE only (it aborts on VR) |
| License | GPL-3.0 with a modding exception ([EXCEPTIONS](../../extern/SkyrimSE_AccurateProjectileCollision/EXCEPTIONS)). We would only call Precision's API, not copy APC code. |
| Read on | 2026-11-29 |

Related: [notes/precision/](../precision/README.md) (melee hits, Precision API, body part design for melee).

## Notes

| File | Contents |
|---|---|
| [how-it-works.md](how-it-works.md) | APC's code walkthrough: two Precision callbacks, the layer and filter logic, quirks |
| [effects-on-injury-engine.md](effects-on-injury-engine.md) | What changes for our arrows, spells and torture spells when a user installs APC |
| [body-part-detection.md](body-part-detection.md) | Design: find the struck bone of an arrow or spell hit and map it to a body part |

## Conclusions

1. APC has **no hit logic and no API of its own**. It only registers two Precision V4 callbacks: one adds the
   projectile / spell / cone layers to Precision's Body layer, the other stops those layers from colliding with the
   character controller of an actor that has a Precision ragdoll. All damage still goes through vanilla code.
2. So no Precision `PreHitCallback` fires for a projectile. The melee design in
   [../precision/body-part-detection.md](../precision/body-part-detection.md) does not cover arrows or spells, even
   with APC installed.
3. Arrows still reach our `ProcessHitData` hook (KNOWLEDGEBASE, 2026-11-10) and `HandleHealthDamage`, so arrow
   classification does not change. With APC, `HitData.hitPosition` and the projectile's `ImpactData` point at a real
   bone. Without APC they point at the capsule.
4. The body part can come from the projectile's impact: hook `Projectile::AddImpact` (vfunc 0xBD), turn the
   collidable into its node, map clone → original with Precision's `GetOriginalFromClone`, and map the bone name to a
   part with the same `body.json` `nodes` list the melee design proposes. One mapping serves both.
5. Our torture spells aim at `NPC Spine2 [Spn2]`. Under APC, a part taken from the impact would put every fire /
   frost / shock torture on the torso. Keep torture spells on their `part_weights` roll, or vary the aim node.
6. A config trap in APC: the cone layer is added to the Body layer under `bEnableArrow`, but it is cut from the
   capsule under `bEnableSpell`. With arrows off and spells on, cone projectiles hit nothing. Our chain's
   direct-land fallback already covers a torture spell that lands nothing.
