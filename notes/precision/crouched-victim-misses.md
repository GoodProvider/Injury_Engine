# Torture swings that miss a crouched victim

## What was seen

- 2026-11-29 play test: whip lashes on Coralyn stopped landing (checkpoint 15). Later, torture punches stopped
  landing once the victim cowered or covered herself.
- Snapshot [2026-11-29-09-15-15](../../checkpoints/2026-11-27-torture-panel/logs/2026-11-29-09-15-15/MANIFEST.txt):
  - Nia's punches on a cowering Coralyn ("is low, aiming down (chest at 0.43 of its height)") landed on 25 of 27
    swings.
  - Swings 22 and 23 missed, and the miss step-in (`2 swings missed at 76, stepping in to 40`,
    [Injury_Engine.log:1027](../../checkpoints/2026-11-27-torture-panel/logs/2026-11-29-09-15-15/Injury_Engine.log#L1027))
    brought the hits back.
  - The log ends at 09:04:24, before the failure the user reported.

## Why (with Precision installed)

See [hit-pipeline.md](hit-pipeline.md).

1. The hit is decided by the fist or whip capsule touching the victim's **ragdoll**, which follows the cowering or
   covering pose. A punch animation made for a standing target passes above a folded body.
2. During a Precision swing, **vanilla hit detection is off** (`AttackHooks::Func1` / `Func2`). A capsule miss means
   no hit; reach and angle no longer matter.
3. Precision bends the attacker's upper body toward the target with `Collision_PitchMult` **only toward a combat
   target**. Torture runs out of combat, so the torturer swings level.
4. Our checkpoint-15 `SetLooking(pitch)` does not feed `Collision_PitchMult`. It probably changes nothing under
   Precision (and nothing for a standing melee swing in vanilla either).
5. Getting closer helps, because the arc goes through more of the body; the 40-unit stop recovered the hits above.
   But it has a floor (capsules overlap, the attacker clips into the victim).
6. A separate cause: `bNoPlayerTeammateAttackCollision` (on by default and in the user's settings) drops **every**
   contact between the player and a teammate, and between two teammates, in or out of combat. Torture between two
   followers, the player and a follower, or a follower and the player can never land a punch or whip hit while
   Precision is active.

## Fixes, ranked

### 1. Set `Collision_PitchMult` ourselves during torture swings (cheap, the right lever)

Implemented 2026-11-29 (`StrikeChain::AimPrecision`), untested. `SetLooking` is kept for now.

In `StrikeChain`, on each swing to a victim, compute the pitch in degrees from the attacker's `NPC Spine2 [Spn2]` to
the victim's aim node (chest, or `NPC Pelvis [Pelv]` for a low victim). This is the same formula as Precision's:
`atan2(dz, sqrt(dx²+dy²))`, negative = down. Then call `attacker->SetGraphVariableFloat("Collision_PitchMult", deg)`.

- Precision leaves the variable alone while the attacker has no combat target and is attacking. It resets it to 0
  when the attack ends, which is fine.
- Write it again each frame of the swing (the chain's 100 ms worker or the glide frame). This survives a reset that
  comes before `meleeAttackState` rises.
- Only when the graph has the variable (`GetGraphVariableFloat` returns true). Without Precision's Nemesis patch it is
  a no-op.
- Replaces `SetLooking` for low victims. Keep `SetLooking` only if testing shows it does something without Precision.

### 2. Land missed torture swings directly when Precision is loaded (robust, covers everything)

Implemented 2026-11-29 for punch / slap (`StrikeChain::LandMissedSwing`), with or without Precision; the whip already
lands on `HitFrame`. No hit sound is played yet.

The spell fallback already does this ("while no real tick ... the chain lands the torture directly", CLAUDE.md
Running tortures). Do the same for punch, slap and whip:

- The miss detector already exists (`attackStart` → `attackStop` with no `NoteMeleeHit`).
- When a swing ends without a hit, the attacker is within the stop distance, and Precision is active for the victim
  (`IsActorActive`), land it ourselves:
  - punch / slap: `MarkQuiet`, `NoteCalm`, `OnDamage(victim, torturer, damage, source)`;
  - whip: `Main.Lash` through the existing lash queue;
  - plus the hit sound or shader on the victim, like the spell fallback.
- This covers poses no pitch can reach (lying down, kneeling) and the teammate filter.
- Risk: hits with no visible contact. Use it only after N misses in a row (2, the same as the step-in), so hits that
  land normally stay the real ones.

### 3. Teammate filter

Only fix 2 covers it. Do not change Precision's settings from our plugin. Mention the setting in README
(compatibility: "with Precision, torture between followers relies on Injury_Engine landing missed swings").

### 4. Do not `ToggleDisableActor` the victim

It looks like it would give the victim back to vanilla detection. Instead it makes the victim unhittable by any
Precision swing ([api.md](api.md#the-toggledisableactor-trap)).

### 5. Whip drift (2026-12-12)

With the pitch written, the whip still missed a ducking victim once the torturer drifted back to about 1.25 m. Only a
whip swing with real contact counts as a hit now, so the miss step in works for the whip. A drift guard (`kDriftSlack`)
steps in again before a swing. See KNOWLEDGEBASE "Whip drift and missed swings".

## To verify in game (when implemented)

- Precision debug draw (`bDebug`, `bDisplayWeaponCapsule`, `bDisplayHitNodeCollisions` in the MCM) shows the fist
  capsule passing over the cowering ragdoll, then dipping into it with the pitch fix.
- `Injury_Engine.log`: no `swings missed` while the victim covers herself; with two followers, the fallback lands
  the swings.
