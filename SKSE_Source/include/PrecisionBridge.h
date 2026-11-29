#pragma once

// Precision (melee physics hits) body parts: a pre-hit callback reads the struck rigid body's skeleton node, maps it to
// the victim's part (body.json "nodes", InjuryEngine::PartForNode) and stashes it for the damage hooks that run right
// after in the same hit (ProcessHitData / HandleHealthDamage) and for the whip lash. Projectiles: a
// Projectile::AddImpact hook maps the struck bone the same way (Accurate Projectile Collision makes projectiles hit
// Precision's bone clones) for arrows and real spells in HandleHealthDamage. Idle without Precision.dll or on VR.
// Design: notes/precision/body-part-detection.md, notes/SkyrimSE_AccurateProjectileCollision/body-part-detection.md.
namespace PrecisionBridge
{
    // kDataLoaded: request the API and register the callback (logs either way).
    void Init();

    // The part Precision's last hit of attacker on victim struck (victim's group index), at most maxAge real seconds
    // old; the stash is used once. -1 when there is none.
    int TakePart(RE::Actor* victim, RE::Actor* attacker, double maxAge);

    // The part the shooter's last projectile struck on victim (Projectile::AddImpact hook; a bone only under Accurate
    // Projectile Collision), at most maxAge real seconds after that impact. Not used up unless consume: a spell's
    // ticks and a concentration spell keep landing on the part its latest impact struck; an arrow (one hit per
    // impact) consumes it. -1 when there is none.
    int TakeProjectilePart(RE::Actor* victim, RE::Actor* attacker, double maxAge, bool consume = false);

    // kPreLoadGame / kNewGame: drop stashed parts.
    void Reset();
}
