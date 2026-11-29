# What APC changes for Injury_Engine

Nothing here requires code changes. Our classification keeps working with APC installed, because APC changes only
**what** a projectile collides with, not how the hit is processed. The table lists what to expect and test.

| Area | Today (vanilla capsule) | With APC |
|---|---|---|
| Arrow classification (`arrow`, bow bash → `bludgeoning`) | The hit sink + `ClassifyMelee` in `ProcessHitData` ([Classifier.cpp:1373](../../SKSE_Source/src/Classifier.cpp#L1373)). The arrow passes through the melee `ProcessHitData` hook (KNOWLEDGEBASE "bash", 2026-11-10). | Same path. Only the collidable differs. |
| Real spell damage (`burning`, `freezing`, `shocking`, `draining`, ...) | Impact → magic application → `ValueModifierEffect` ticks inside `MagicScope` | Same. More bolts miss a crouched or partly covered actor, so there are fewer hits, not different ones. |
| Arrow / spell body part | `PickPart` weighted random ([InjuryEngine.cpp:862](../../SKSE_Source/src/InjuryEngine.cpp#L862)) | Still random. APC gives no part on its own. See [body-part-detection.md](body-part-detection.md). |
| Torture fire / frost / shock (strike chain) | `LaunchAimed` launches the spell's projectile from the hand at `NPC Spine2 [Spn2]` ([StrikeChain.cpp:44](../../SKSE_Source/src/StrikeChain.cpp#L44), [:282-307](../../SKSE_Source/src/StrikeChain.cpp#L282)). If no real tick arrives within 0.6 s, the chain lands the torture itself ([:377](../../SKSE_Source/src/StrikeChain.cpp#L377)). | Aiming at a live bone suits APC well: Spine2 is where the ragdoll is, even when the victim cowers. A bolt that still misses (an arm in the way of a covering pose) is covered by the direct-land fallback. No change is needed. |
| Torture spells with `bEnableArrow = false`, `bEnableSpell = true` | Not applicable | If the projectile is on `kConeProjectile`, it hits nothing ([how-it-works.md](how-it-works.md) "Cone layer mismatch"). The fallback lands the torture anyway, without visual impacts. A log line saying "projectile landed nothing" would help diagnose this. |
| Torture punches / slaps / whip | Precision (melee), not APC | Not affected |
| Followers shooting followers | Lands | Lands (Precision's teammate filter is melee only) |
| Victims beyond 4000 units of the player | Capsule | Capsule (not Precision-active) |
| VR | Not applicable | APC aborts on VR |

## Things to watch in a play test with APC

1. A bow on a cowering torture victim: does `ProcessHitData` still log the arrow (`[hook] ProcessHitData ...
   weapon:<bow>`), and is `HitData.hitPosition` now on a bone? Verbose logging shows the hook line. The position is
   not logged yet, see the design.
2. The `Torture Flames` / `Frostbite` / `Sparks` chain: count real ticks (`StrikeChain::NoteSpellTick`) against
   direct lands. Many direct lands with APC means bolts are missing the ragdoll.
3. Sparks is a beam. Check whether it lands real ticks at all under APC (open question in
   [how-it-works.md](how-it-works.md)).
