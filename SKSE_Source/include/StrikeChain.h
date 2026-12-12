#pragma once

// Running tortures (Injury_Engine_TortureSlot): the strikes themselves run here, so the next swing starts the moment
// the last one ends instead of after a round of Papyrus calls (2026-11-28: Papyrus overhead made 1.5-3 s gaps).
//
//   whip / slap / punch: an animation graph sink on the torturer sends the next "attackStart" on each "attackStop";
//                        the whip's "HitFrame" queues a lash for Papyrus (mod event Injury_Engine_Lash, TakeLashes),
//                        which plays the impact and lands the torture (Main.Lash). A watchdog re-sends attackStart
//                        (drawing first when sheathed) when no swing started for kSwingStall seconds.
//                        Before each swing the distance is checked: above reach the chain pauses; up to
//                        kDriftFactor x reach it glides the torturer straight at the victim (SetPosition every frame,
//                        facing it) to kStepShare x reach, then swings again; farther, it sends mod event
//                        Injury_Engine_Close (sender = the torturer; the slot walks over) and swings again once back
//                        in reach (2026-11-28: a KeepOffsetFromActor step-in walked a semicircle after each swing).
//                        Misses: kMissesToClose swings in a row with no real hit (NoteMeleeHit) glide the torturer in
//                        to a closer stop. A low victim (chest node under kLowShare of its height: cowering, covering
//                        itself) gets a closer stop and the torturer is pitched down at its pelvis (SetLooking) before
//                        each swing (2026-11-29: the whip drifted to 1.26 m over a covering victim and stopped hitting).
//   fire / frost / shock: the Torture spell's projectile is launched from the right hand's magic node, aimed at the
//                        victim's chest (Projectile::Launch every kCastRepeat; CastSpellImmediate aims along the
//                        caster's heading from the hand and went past the victim's side, 2026-11-28), with the cast
//                        pose; Magicka is drained at the spell's cost per second; when it runs out the cast stops and
//                        starts again once Magicka is back to half of its max. While no real tick from the torturer
//                        arrives (NoteSpellTick) the torture is applied directly, as the effect hook would, with the
//                        effect's shader and hit art on the victim.
//
// A worker thread wakes every 100 ms (every frame while a torturer glides) and posts one game-thread task that walks the chains. Nothing is saved: the slot
// starts the chain again after a load (StartStrikes is idempotent).
namespace StrikeChain
{
    // kDataLoaded: starts the worker thread.
    void Init();
    // kPreLoadGame / kNewGame: drops every chain.
    void Reset();

    // Starts (or refreshes after a 3D reload) the chain of attacker on victim. spell set = a spell chain, whip = the
    // whip's HitFrame queues lashes, reach = the distance (units, between centers) a swing connects (0 = no check),
    // maxSwings > 0 (melee only; Torture_Target) = no swing after that many, the chain ends itself once the last swing
    // is over (its attackStop, or kLastSwingWait after it); 0 = until Stop (torture slots).
    void Start(RE::Actor* attacker, RE::Actor* victim, bool whip, RE::SpellItem* spell, float reach, std::int32_t maxSwings = 0);
    void Stop(RE::Actor* attacker);
    bool IsStriking(RE::Actor* attacker);
    // Whether attacker's strikes reached the victim since ResetLanded: a whip HitFrame (a lash), a real melee hit, a
    // missed punch / slap landed directly, a real or direct spell tick. Kept when the chain stops (a walk-away); the
    // torture slot gives up when nothing landed within injury_engine.action.torture_start_seconds.
    void ResetLanded(RE::Actor* attacker);
    bool HasLanded(RE::Actor* attacker);
    std::int32_t SwingCount(RE::Actor* attacker);

    // A real melee hit of attacker on victim (TESHitEvent): the running swing connected. kMissesToClose swings in a
    // row without one glide the torturer in closer (each time kTightenStep closer, down to kStepMin).
    void NoteMeleeHit(RE::FormID attacker, RE::FormID victim);

    // A real "Torture" spell tick from caster landed (ValueModifierEffect hook): no direct tick is needed.
    void NoteSpellTick(RE::Actor* caster);

    // Queued whip lashes as [attacker, victim, attacker, victim, ...]; empties the queue.
    std::vector<RE::Actor*> TakeLashes();
}
