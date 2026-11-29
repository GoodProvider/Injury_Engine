#pragma once

// SkyrimNet decorators for the torture action YAML: which torture methods an actor can use right now, so the LLM is
// offered only those (SpeakerTorturesTarget, Torture_Target). Mirrors Injury_Engine_Actions.MethodsFor:
//   whip:               "NPC must already carry a whip" (GLOB 0x801) off, or the actor carries the padded whip (0x803);
//   pinch slap pull punch: always;
//   fire / frost / shock: the actor knows the Torture spell (0x816 / 0x817 / 0x818) or vanilla Flames / Frostbite /
//                       Sparks.
// Decorator callbacks run on SkyrimNet threads, so they only read a per-actor cache; a missing or old entry queues a
// refresh on the game thread (inventory and spell lists are never read off it). Until the first refresh an actor
// gets the safe default: the hand methods, plus the whip when the setting is off.
//
//   injury_engine_torture_methods(uuid)      "whip|pinch|..." every usable method (type parameter)
//   injury_engine_torture_hints(uuid)        "whip (...), pinch (...)" the same with each source's action.hint
//   injury_engine_strike_methods(uuid)       usable methods without the spells (Torture_Target)
//   injury_engine_strike_hints(uuid)
//   injury_engine_torture_methods_any(uuid)  methods any actor can use (TargetTorturesSpeaker: the torturer is the
//   injury_engine_torture_hints_any(uuid)    target, unknown when the text is rendered)
namespace TortureMethods
{
    // kDataLoaded, after TruceDecision::Init (which resolves the SkyrimNet API).
    void Init();
    // New game / load: drops the cache.
    void Reset();
}
