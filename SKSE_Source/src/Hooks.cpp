#include "Classifier.h"
#include "InjuryConfig.h"
#include "InjuryEngine.h"
#include "PrecisionBridge.h"
#include "StrikeChain.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>

#include <cctype>

#include <windows.h>

// Vtable hooks on Character and PlayerCharacter:
//   MagicTarget::AddTarget          every effect applied to an actor, with the magic item and caster
//                                   (instant potions included), so healing sources can be named.
//   Actor::HandleHealthDamage       weapon and projectile hits including concentration beam ticks (slot 0x104 on
//                                   SE / AE, 0x106 on VR). It reports health already taken, so it gives back
//                                   what the engine did not keep (punches, real hits replacing torture, missed ticks)
//   ActorValueOwner::ModActorValue  other health damage when not nested inside HandleHealthDamage
// Vtable hooks on ValueModifierEffect and DualValueModifierEffect:
//   ModifyActorValue (0x20)         the per-tick change of a value-modifier effect; "Torture" Health ticks are
//                                   blocked here before they land (the AV argument is kNone, the effect's own AV is
//                                   the member `actorValue`), and the dual Stamina / Magicka drain is applied by us
// Call hooks (SE / AE):
//   GetFactionFightReaction         in the victim's hit handling (the Simple Offence Suppression site): a Padded
//                                   Whip lash on a neutral victim reads as an ally hit, so it starts no combat
//   ProcessHitData                  in the melee hit handler, before health is taken: a torture melee hit (a punch)
//                                   becomes torture points and its damage is zeroed, so it can't kill; a Torture Padded Whip
//                                   hit is zeroed too (its lash ENCH brings the torture)
// Damage is classified (Classifier) and handed to InjuryEngine::OnDamage, which may reduce it (torture wounds
// absorb their share; torture damage itself is taken whole). HandleHealthDamage's own nested ModActorValue calls are not counted twice.
namespace
{
    constexpr std::size_t kMagicTargetVtbl = 4;  // Actor bases: TESObjectREFR (0-3), MagicTarget (4)
    constexpr std::size_t kActorValueOwnerVtbl = 5;
    constexpr std::size_t kAddTargetIdx = 0x1;
    constexpr std::size_t kModActorValueIdx = 0x6;
    constexpr std::size_t kModifyEffectActorValueIdx = 0x20;  // ValueModifierEffect::ModifyActorValue (DualValueModifierEffect overrides it)
    constexpr std::size_t kHandleHealthDamageIdx = 0x104;  // Actor::HandleHealthDamage (SE / AE); CommonLib slot comments are hex
    // VR moves Actor's virtuals from 0xA6 on by +2 (0x104 on VR is StartPowerAttackCoolDown); CommonLib dispatches
    // HandleHealthDamage as RelocateVirtual(0x104, 0x106) (src/RE/A/Actor.cpp)
    constexpr std::size_t kHandleHealthDamageIdxVR = 0x106;

    thread_local int g_inHandle = 0;

    // Precision's pre-hit callback runs right before DealDamage in the same call stack: a stashed part older than this
    // belongs to another hit.
    constexpr double kPrecisionMeleeAge = 0.1;
    // projectile ages are seconds of running play (PrecisionBridge::GameSeconds): a pause does not age the impact
    constexpr double kPrecisionProjectileAge = 1.0;  // arrow / spell ticks after the last impact of that shooter
    // a free Torture spell's ticks: concentration ticks keep landing up to ~2 s after the last impact (checkpoint 24)
    constexpr double kTortureProjectileAge = 3.0;

    // Melee hits ProcessHitData zeroed (torture points taken, or the Torture Padded Whip), per victim: the next
    // HandleHealthDamage call for that victim by the same attacker within 100 ms, on any thread, only gives back what
    // still landed. Each mark is used once, so a second hit right after is counted normally; another attacker's hit
    // in that window neither uses the mark nor is swallowed by it (a null attacker on either side still matches).
    struct HandledMark
    {
        std::chrono::steady_clock::time_point when;
        RE::FormID attacker = 0;
    };
    std::mutex g_handledLock;
    std::unordered_map<RE::FormID, HandledMark> g_handled;

    // Order probe (verbose only): ProcessHitData (37673) and FightReaction (37672) share one counter, so the log shows
    // which runs first for a hit. Phase B of the swing-based ally override needs ProcessHitData first.
    std::atomic<std::uint32_t> g_hitSeq{ 0 };

    void MarkHandled(RE::Actor* victim, RE::Actor* attacker)
    {
        std::lock_guard lock(g_handledLock);
        if (g_handled.size() > 256) {
            g_handled.clear();
        }
        g_handled[victim->GetFormID()] = { std::chrono::steady_clock::now(), attacker ? attacker->GetFormID() : 0 };
    }

    bool TakeHandled(RE::Actor* victim, RE::Actor* attacker)
    {
        if (!victim) {
            return false;
        }
        std::lock_guard lock(g_handledLock);
        const auto it = g_handled.find(victim->GetFormID());
        if (it == g_handled.end()) {
            return false;
        }
        const RE::FormID attackerId = attacker ? attacker->GetFormID() : 0;
        if (attackerId != 0 && it->second.attacker != 0 && attackerId != it->second.attacker) {
            return false;  // another attacker's hit: the mark waits for its own call
        }
        const bool fresh = std::chrono::steady_clock::now() - it->second.when < std::chrono::milliseconds(100);
        g_handled.erase(it);
        return fresh;
    }

    bool Verbose()
    {
        return spdlog::default_logger_raw()->should_log(spdlog::level::debug);
    }

    // Does a torture tick keep health? `before` / `after` around the hooked call (and our restore); `change` is
    // health after minus before (a blocked tick reads +0.000).
    void ProbeTorture(const char* hook, RE::Actor* victim, RE::Actor* attacker, float damage, float kept, float before, float after)
    {
        if (!Verbose()) {
            return;
        }
        SKSE::log::debug("[hook] {} torture victim:{:08X} attacker:{:08X} damage:{:.3f} kept:{:.3f} health:{:.2f} -> {:.2f} change:{:+.3f}", hook,
            victim->GetFormID(), attacker ? attacker->GetFormID() : 0, damage, kept, before, after, after - before);
    }

    bool FromThisPlugin(const RE::TESForm* form)
    {
        const auto* file = form ? form->GetFile(0) : nullptr;
        return file && file->GetFilename() == "Injury_Engine.esp";
    }

    // At most one always-on line per second per (hook, actor).
    bool Throttle(std::string_view hook, RE::Actor* actor)
    {
        static std::mutex lock;
        static std::unordered_map<std::string, std::chrono::steady_clock::time_point> last;
        const auto now = std::chrono::steady_clock::now();
        std::lock_guard guard(lock);
        if (last.size() > 256) {
            last.clear();
        }
        auto& when = last[std::format("{}|{:08X}", hook, actor->GetFormID())];
        if (when != std::chrono::steady_clock::time_point{} && now - when < std::chrono::seconds(1)) {
            return false;
        }
        when = now;
        return true;
    }

    // Inside a Recover-flagged Health effect's change (a Fortify Health ending): what it takes is no wound.
    thread_local int g_inBuff = 0;
    constexpr double kBuffWindow = 1.0;  // real seconds after a buff change in which uncaused health loss is its doing

    struct BuffScope
    {
        BuffScope() { ++g_inBuff; }
        ~BuffScope() { --g_inBuff; }
    };

    // Health the Health damage modifier holds (what damage took and nothing restored yet). A max-health shrink (a
    // Fortify Health ending, whatever its archetype) lowers health without touching it.
    float HealthDamaged(RE::Actor* actor)
    {
        return -actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kHealth);
    }

    // Uncaused health loss from a buff change: passed through untouched, logged (always on, throttled).
    // `shrink`: HandleHealthDamage reported more loss than the damage modifier holds (it runs after the damage), so
    // the loss is max health shrinking, not damage.
    bool BuffChange(const char* hook, RE::Actor* actor, float value, bool shrink = false)
    {
        if (!actor || (!shrink && g_inBuff == 0 && !Classifier::RecentBuffChange(actor, kBuffWindow))) {
            return false;
        }
        if (shrink) {
            Classifier::NoteBuffChange(actor);  // a held uncaused loss around it is the buff's doing too
        }
        if (Throttle(std::format("buff {}", hook), actor)) {
            auto* av = actor->AsActorValueOwner();
            SKSE::log::info("[buff] {} {:08X} value:{:.2f} health:{:.1f}/{:.1f} damageMod:{:.1f} nested:{} shrink:{}: health change from a buff ending, not a wound",
                hook, actor->GetFormID(), value, av->GetActorValue(RE::ActorValue::kHealth), av->GetPermanentActorValue(RE::ActorValue::kHealth),
                -HealthDamaged(actor), g_inBuff > 0, shrink);
        }
        return true;
    }

    struct HandleScope
    {
        HandleScope() { ++g_inHandle; }
        ~HandleScope() { --g_inHandle; }
    };

    template <class T>
    struct AddTarget
    {
        static bool thunk(RE::MagicTarget* a_this, RE::MagicTarget::AddTargetData& a_data)
        {
            // read before the call: an instant heal (werewolf FeedBoost) has already landed when it returns
            auto* before = skyrim_cast<RE::Actor*>(a_this);
            const bool hurt = before && before->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kHealth) < -0.5f;
            const bool added = func(a_this, a_data);
            if (Verbose()) {
                // refused applications only for torture effects: a cloak / aura pulses every actor around several
                // times a second and would bury every other line
                const auto* mgef = a_data.effect ? a_data.effect->baseEffect : nullptr;
                const int torture = mgef ? Classifier::TortureSourceOfEffect(mgef) : -1;
                if (added || torture >= 0) {
                    SKSE::log::debug("[hook] AddTarget victim:{:08X} effect:{:08X} item:{:08X} caster:{:08X} added:{} torture source:{}",
                        before ? before->GetFormID() : 0, mgef ? mgef->GetFormID() : 0, a_data.magicItem ? a_data.magicItem->GetFormID() : 0,
                        a_data.caster ? a_data.caster->GetFormID() : 0, added, torture);
                }
            }
            if (added) {
                auto* actor = skyrim_cast<RE::Actor*>(a_this);
                InjuryEngine::NoteHealingSource(actor, a_data.caster, a_data.magicItem, a_data.effect, hurt);
                Classifier::NoteEffect(actor, a_data.effect, a_data.caster);
            }
            return added;
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    template <class T>
    struct HandleHealthDamage
    {
        static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
        {
            if (a_damage == 0.0f) {
                TakeHandled(a_this, a_attacker);  // the zeroed hit itself: its mark must not swallow the next damage
            }
            if (InjuryEngine::IsInternalDamage() || a_damage == 0.0f) {
                if (Verbose() && a_damage != 0.0f) {
                    SKSE::log::debug("[hook] HandleHealthDamage victim:{:08X} damage:{:.2f} internal, passed", a_this->GetFormID(), a_damage);
                }
                return func(a_this, a_attacker, a_damage);
            }
            if (!a_attacker && BuffChange("HandleHealthDamage", a_this, a_damage, a_damage < 0.0f && HealthDamaged(a_this) + 0.5f < -a_damage)) {
                HandleScope scope;
                return func(a_this, a_attacker, a_damage);
            }
            const float amount = std::fabs(a_damage);
            bool physicalMelee = false;
            bool unarmedForm = false;
            bool uncaused = false;
            const int source = Classifier::Classify(a_this, a_attacker, &physicalMelee, &unarmedForm, &uncaused);
            SKSE::log::debug("[hook] HandleHealthDamage victim:{:08X} attacker:{:08X} damage:{:.2f} damageMod:{:.1f} source:{} physical:{} unarmed:{}",
                a_this->GetFormID(), a_attacker ? a_attacker->GetFormID() : 0, a_damage, -HealthDamaged(a_this), InjuryEngine::SourceId(source),
                physicalMelee, unarmedForm);
            if (uncaused) {
                // scripted damage: the game keeps it; it becomes a wound only if it sticks (InjuryEngine::NoteUncaused)
                {
                    HandleScope scope;
                    func(a_this, a_attacker, a_damage);
                }
                InjuryEngine::NoteUncaused(a_this, amount, source, a_this->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth));
                return;
            }
            if (source >= 0 && InjuryConfig::IsTorture(source)) {
                Classifier::MarkQuiet(a_this);  // no vanilla hit bark over the torture narration
                Classifier::NoteCalm(a_this, a_attacker);  // and no fight back
            }
            // torture melee hits and Torture Padded Whip hits zeroed by ProcessHitData: only give back what still landed
            // (ProcessHitData classified the swing itself, so Classify here may name another source for it: a melee
            // result, a torture result or the whip all take the mark)
            const bool handled = (physicalMelee || source == -1 || (source >= 0 && InjuryConfig::IsTorture(source))) && TakeHandled(a_this, a_attacker);
            // a real melee hit: the part Precision saw it strike; an arrow or a real spell tick: the part its projectile
            // struck (Accurate Projectile Collision); none without Precision. An arrow comes as a weapon hit (the bow's
            // HitData, physicalMelee true) with no Precision melee stash, so the weapon path falls back to the
            // projectile part and uses it up (one arrow, one impact).
            int part = -1;
            if (!handled && source >= 0) {
                if (physicalMelee) {
                    part = PrecisionBridge::TakePart(a_this, a_attacker, kPrecisionMeleeAge);
                    if (part < 0) {
                        part = PrecisionBridge::TakeProjectilePart(a_this, a_attacker, kPrecisionProjectileAge, true);
                    }
                } else if (!InjuryConfig::IsTorture(source)) {
                    part = PrecisionBridge::TakeProjectilePart(a_this, a_attacker, kPrecisionProjectileAge);
                }
            }
            const float kept = handled  ? 0.0f
                               : source >= 0 ? InjuryEngine::OnDamage(a_this, a_attacker, amount, source, physicalMelee, unarmedForm, true, true, part)
                                             : amount;
            auto* av = a_this->AsActorValueOwner();
            const float before = av->GetActorValue(RE::ActorValue::kHealth);
            {
                HandleScope scope;
                func(a_this, a_attacker, std::copysign(kept, a_damage));
            }
            // The game took `amount` before calling this; give back what the engine did not keep (torture ticks: all
            // of it, TakeHealth applies the floor-limited loss; real hits: the share torture wounds absorbed).
            if (kept < amount) {
                InjuryEngine::RestoreHealth(a_this, amount - kept);
            }
            if (source >= 0 && InjuryConfig::IsTorture(source)) {
                ProbeTorture("HandleHealthDamage", a_this, a_attacker, a_damage, kept, before, av->GetActorValue(RE::ActorValue::kHealth));
            }
            if (Verbose()) {
                SKSE::log::debug("[hook] HandleHealthDamage victim:{:08X} kept:{:.2f} health:{:.2f} -> {:.2f}", a_this->GetFormID(), kept,
                    before, av->GetActorValue(RE::ActorValue::kHealth));
            }
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    template <class T>
    struct ModActorValue
    {
        static void thunk(RE::ActorValueOwner* a_this, RE::ACTOR_VALUE_MODIFIER a_modifier, RE::ActorValue a_av, float a_value)
        {
            if (a_modifier == RE::ACTOR_VALUE_MODIFIER::kTemporary && a_av == RE::ActorValue::kHealth && a_value < 0.0f) {
                // max health shrinks (a fortify ending): the health it takes in the same moment is no wound
                Classifier::NoteBuffChange(skyrim_cast<RE::Actor*>(a_this));
            }
            if (a_modifier == RE::ACTOR_VALUE_MODIFIER::kDamage && a_av == RE::ActorValue::kHealth && a_value < 0.0f &&
                g_inHandle == 0 && !InjuryEngine::IsInternalDamage()) {
                if (auto* actor = skyrim_cast<RE::Actor*>(a_this); actor && !BuffChange("ModActorValue", actor, a_value)) {
                    bool uncaused = false;
                    const int source = Classifier::Classify(actor, nullptr, nullptr, nullptr, &uncaused);
                    SKSE::log::debug("[hook] ModActorValue victim:{:08X} damage:{:.2f} source:{}", actor->GetFormID(), a_value,
                        InjuryEngine::SourceId(source));
                    if (source >= 0 && InjuryConfig::IsTorture(source)) {
                        Classifier::MarkQuiet(actor);
                    }
                    if (uncaused) {
                        func(a_this, a_modifier, a_av, a_value);
                        InjuryEngine::NoteUncaused(actor, -a_value, source, a_this->GetActorValue(RE::ActorValue::kHealth));
                        return;
                    }
                    if (source >= 0) {
                        const float damage = a_value;
                        a_value = -InjuryEngine::OnDamage(actor, nullptr, -a_value, source, false, false, false);  // taken after this call
                        if (InjuryConfig::IsTorture(source)) {
                            auto* av = actor->AsActorValueOwner();
                            const float before = av->GetActorValue(RE::ActorValue::kHealth);
                            func(a_this, a_modifier, a_av, a_value);
                            ProbeTorture("ModActorValue", actor, nullptr, damage, -a_value, before, av->GetActorValue(RE::ActorValue::kHealth));
                            return;
                        }
                    }
                }
            } else if (a_modifier == RE::ACTOR_VALUE_MODIFIER::kDamage && a_av == RE::ActorValue::kHealth && a_value < 0.0f && Verbose()) {
                auto* actor = skyrim_cast<RE::Actor*>(a_this);
                SKSE::log::debug("[hook] ModActorValue victim:{:08X} damage:{:.2f} skipped (in HandleHealthDamage:{} internal:{})",
                    actor ? actor->GetFormID() : 0, a_value, g_inHandle > 0, InjuryEngine::IsInternalDamage());
            }
            func(a_this, a_modifier, a_av, a_value);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // The per-tick call that actually changes the actor value of a value-modifier effect (HandleHealthDamage only
    // reports a change already made). A "Torture" effect, or any Health effect on a "Torture" spell, never
    // touches Health: the tick becomes torture points (OnDamage, whose TakeHealth keeps the floor). The dual
    // variant (frost / shock) still drains its second value (Stamina / Magicka) here.
    // Tag only gives each hooked vtable its own `func` (1: AbsorbEffect, which inherits the plain call).
    template <bool Dual, int Tag = 0>
    struct ModifyEffectActorValue
    {
        static void thunk(RE::ValueModifierEffect* a_this, RE::Actor* a_actor, float a_value, RE::ActorValue a_av)
        {
            const auto* mgef = a_this && a_this->effect ? a_this->effect->baseEffect : nullptr;
            // The engine passes kNone here; the effect's own value is the member set by SetActorValue.
            const auto effectAv = a_av != RE::ActorValue::kNone ? a_av : (a_this ? a_this->actorValue : RE::ActorValue::kNone);
            if (Verbose() && FromThisPlugin(mgef)) {
                SKSE::log::debug("[hook] effect{} victim:{:08X} effect:{:08X} spell:{:08X} av:{} member:{} value:{:.3f} torture source:{}",
                    Dual ? " (dual)" : "", a_actor ? a_actor->GetFormID() : 0, mgef->GetFormID(), a_this->spell ? a_this->spell->GetFormID() : 0,
                    static_cast<int>(a_av), static_cast<int>(a_this->actorValue), a_value, Classifier::TortureSourceOfEffect(mgef));
            }
            if (effectAv != RE::ActorValue::kHealth || a_value >= 0.0f || !a_actor || !mgef) {
                return func(a_this, a_actor, a_value, a_av);
            }
            int source = Classifier::TortureSourceOfEffect(mgef);
            const bool tortureEffect = source >= 0;
            if (!tortureEffect) {
                source = Classifier::TortureSourceOfSpell(a_this->spell);
            }
            if (source < 0) {
                if (mgef->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kRecover)) {
                    // a Recover Health effect only moves max health (Fortify Health ending, a max-health drain):
                    // whatever health it takes now, nested or a moment later, is not a wound
                    Classifier::NoteBuffChange(a_actor);
                    SKSE::log::debug("[hook] effect{} victim:{:08X} effect:{:08X} value:{:.3f} recover: buff change", Dual ? " (dual)" : "",
                        a_actor->GetFormID(), mgef->GetFormID(), a_value);
                    BuffScope scope;
                    return func(a_this, a_actor, a_value, a_av);
                }
                // A real Health damage tick (Vampiric Drain, poison, a burning spell): the damage it causes below is
                // classified by this effect, not by the weapon in the caster's other hand.
                if (const int health = Classifier::HealthSourceOfEffect(mgef); health >= 0) {
                    const auto caster = a_this->GetCasterActor();
                    Classifier::MagicScope scope(health, caster ? caster->GetFormID() : 0);
                    return func(a_this, a_actor, a_value, a_av);
                }
                return func(a_this, a_actor, a_value, a_av);
            }
            const auto caster = a_this->GetCasterActor();
            auto* attacker = caster.get();
            auto* av = a_actor->AsActorValueOwner();
            const float before = av->GetActorValue(RE::ActorValue::kHealth);
            Classifier::MarkQuiet(a_actor);
            Classifier::NoteCalm(a_actor, attacker);
            if (tortureEffect) {
                StrikeChain::NoteSpellTick(attacker);  // a running torture's cast landed: no direct tick needed
                // a free cast's impact part (never stashed for a strike chain's casts): every tick lands there
                const int part = PrecisionBridge::TakeProjectilePart(a_actor, attacker, kTortureProjectileAge);
                InjuryEngine::OnDamage(a_actor, attacker, std::fabs(a_value), source, false, false, true, true, part);
            }
            if constexpr (Dual) {
                if (mgef->data.secondaryAV != RE::ActorValue::kNone && mgef->data.secondaryAV != RE::ActorValue::kHealth) {
                    av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, mgef->data.secondaryAV, -std::fabs(a_value) * mgef->data.secondAVWeight);
                }
            }
            SKSE::log::debug("[hook] ModifyActorValue{} victim:{:08X} caster:{:08X} effect:{:08X} value:{:.3f} source:{} blocked", Dual ? " (dual)" : "",
                a_actor->GetFormID(), attacker ? attacker->GetFormID() : 0, mgef->GetFormID(), a_value, InjuryEngine::SourceId(source));
            ProbeTorture(Dual ? "DualValueModifierEffect" : "ValueModifierEffect", a_actor, attacker, a_value, 0.0f, before,
                av->GetActorValue(RE::ActorValue::kHealth));
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // The hit handler asks how the victim feels about its attacker; neutral means the hit is an attack (combat,
    // assault). A whip lash or torture punch is torture, not aggression: report an ally and ignore the friendly hit as well.
    struct FightReaction
    {
        static RE::FIGHT_REACTION thunk(RE::Actor* a_subject, RE::Actor* a_attacker)
        {
            const auto reaction = func(a_subject, a_attacker);
            if (Verbose() && a_subject && a_attacker) {
                SKSE::log::debug("[hook] fight reaction seq:{} {:08X} -> {:08X} reaction:{} torture attacker:{}", ++g_hitSeq, a_subject->GetFormID(),
                    a_attacker->GetFormID(), static_cast<int>(reaction), Classifier::IsTortureAttacker(a_attacker));
            }
            if (reaction == RE::FIGHT_REACTION::kNeutral && a_subject && a_attacker && Classifier::IsTortureAttacker(a_attacker) &&
                !a_subject->IsHostileToActor(a_attacker)) {
                Classifier::SuppressFriendHits(a_subject);
                SKSE::log::debug("[hook] fight reaction {:08X} -> {:08X}: torture hit, ally", a_subject->GetFormID(), a_attacker->GetFormID());
                return RE::FIGHT_REACTION::kAlly;
            }
            return reaction;
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // The melee hit handler hands its HitData to the victim before any health is taken. A torture melee hit
    // (a punch) becomes torture points here and its damage is zeroed, so a punch can't kill: HandleHealthDamage only
    // reports health already taken, too late for a hit that is lethal by itself.
    struct ProcessHitData
    {
        static void thunk(RE::Actor* a_victim, RE::HitData& a_hit)
        {
            if (Verbose() && a_victim) {
                auto aggressor = a_hit.aggressor.get();
                SKSE::log::debug("[hook] ProcessHitData seq:{} victim:{:08X} attacker:{:08X} weapon:{:08X} damage:{:.2f}", ++g_hitSeq,
                    a_victim->GetFormID(), aggressor ? aggressor->GetFormID() : 0, a_hit.weapon ? a_hit.weapon->GetFormID() : 0, a_hit.totalDamage);
            }
            if (a_victim && !a_victim->IsDead() && a_hit.totalDamage > 0.0f && !InjuryEngine::IsInternalDamage()) {
                auto attackerPtr = a_hit.aggressor.get();
                auto* attacker = attackerPtr.get();
                bool unarmedForm = false;
                // the swing that connected (a_hit.weapon, null = fists), not what Classify guesses from equipped gear
                // and recent events: a live torture spell effect must not turn a punch into a spell tick
                const int source = Classifier::ClassifyMelee(a_victim, attacker, a_hit.weapon,
                    a_hit.flags.any(RE::HitData::Flag::kBash, RE::HitData::Flag::kTimedBash), &unarmedForm);
                if (source >= 0 && InjuryConfig::IsTorture(source)) {
                    const float damage = a_hit.totalDamage;
                    Classifier::MarkQuiet(a_victim);
                    Classifier::NoteCalm(a_victim, attacker);
                    // the part Precision's pre-hit callback saw this swing strike (same hit, just before)
                    const int part = PrecisionBridge::TakePart(a_victim, attacker, kPrecisionMeleeAge);
                    InjuryEngine::OnDamage(a_victim, attacker, damage, source, true, unarmedForm, true, true, part);
                    a_hit.totalDamage = 0.0f;
                    a_hit.physicalDamage = 0.0f;
                    a_hit.bonusHealthDamageMult = 0.0f;
                    MarkHandled(a_victim, attacker);
                    SKSE::log::debug("[hook] ProcessHitData torture victim:{:08X} attacker:{:08X} source:{} damage:{:.2f} -> 0",
                        a_victim->GetFormID(), attacker ? attacker->GetFormID() : 0, InjuryEngine::SourceId(source), damage);
                } else if (source == -1) {
                    // The Torture Padded Whip: its lash ENCH brings the torture (OnLash), the weapon hit itself must not take health.
                    const float damage = a_hit.totalDamage;
                    a_hit.totalDamage = 0.0f;
                    a_hit.physicalDamage = 0.0f;
                    a_hit.bonusHealthDamageMult = 0.0f;
                    MarkHandled(a_victim, attacker);
                    SKSE::log::debug("[hook] ProcessHitData padded whip victim:{:08X} attacker:{:08X} damage:{:.2f} -> 0", a_victim->GetFormID(),
                        attacker ? attacker->GetFormID() : 0, damage);
                }
            }
            func(a_victim, a_hit);
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };

    // True when the page holding [a_address, a_address + a_size) is committed and executable (safe to read code bytes).
    bool ReadableCode(std::uintptr_t a_address, std::size_t a_size)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(a_address), &info, sizeof(info)) == 0 || info.State != MEM_COMMIT) {
            return false;
        }
        constexpr DWORD kExec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if ((info.Protect & kExec) == 0 || (info.Protect & PAGE_GUARD) != 0) {
            return false;
        }
        const auto regionEnd = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
        return a_address + a_size <= regionEnd;
    }

    // A call site may already be hooked by someone else. Another SKSE plugin's write_call chains fine (its trampoline
    // jumps into its own DLL), but a .NET Script Framework hook does not: its stub finds the hook by the return address
    // on the stack, so calling it from our thunk throws "Trying to invoke missing hook" (crash 2026-11-29). The E8 call
    // at a_site is followed through trampoline jumps (FF 25 abs64, E9 rel32); chainable when it ends in the game or in
    // a loaded DLL that is not NetScriptFramework, not when it ends in anonymous code or in NetScriptFramework.
    bool CallSiteChainable(std::uintptr_t a_site, const char* a_name)
    {
        const auto gameBase = REL::Module::get().base();
        const HMODULE game = GetModuleHandleW(nullptr);
        const auto inGame = [game](std::uintptr_t a_address) {
            HMODULE owner = nullptr;
            return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(a_address), &owner) && owner == game;
        };
        std::uintptr_t dest = a_site + 5 + static_cast<std::intptr_t>(*reinterpret_cast<const std::int32_t*>(a_site + 1));
        for (int hop = 0; hop < 4; ++hop) {
            if (inGame(dest)) {
                return true;
            }
            if (!ReadableCode(dest, 14)) {
                break;
            }
            const auto* code = reinterpret_cast<const std::uint8_t*>(dest);
            if (code[0] == 0xFF && code[1] == 0x25 && *reinterpret_cast<const std::int32_t*>(dest + 2) == 0) {
                dest = *reinterpret_cast<const std::uintptr_t*>(dest + 6);
            } else if (code[0] == 0xE9) {
                dest = dest + 5 + static_cast<std::intptr_t>(*reinterpret_cast<const std::int32_t*>(dest + 1));
            } else {
                break;
            }
        }
        if (inGame(dest)) {
            return true;
        }
        HMODULE module = nullptr;
        std::string moduleName;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(dest), &module) && module) {
            char buffer[MAX_PATH]{};
            if (GetModuleFileNameA(module, buffer, MAX_PATH) > 0) {
                moduleName = buffer;
                if (const auto slash = moduleName.find_last_of("\\/"); slash != std::string::npos) {
                    moduleName.erase(0, slash + 1);
                }
            }
        }
        std::string lower = moduleName;
        for (auto& c : lower) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (module && !moduleName.empty() && lower.rfind("netscriptframework", 0) != 0) {
            SKSE::log::info("{} call site {:X} already hooked by {}: chaining", a_name, a_site - gameBase, moduleName);
            return true;
        }
        SKSE::log::warn("{} hook skipped: call site {:X} already hooked by {} (.NET Script Framework?), which can't be chained",
            a_name, a_site - gameBase, moduleName.empty() ? "code outside any module"s : moduleName);
        return false;
    }

    void InstallProcessHitData()
    {
        if (REL::Module::IsVR()) {
            SKSE::log::warn("ProcessHitData hook skipped on VR (call site not verified); punches are restored after the hit");
            return;
        }
        REL::Relocation<std::uintptr_t> target{ REL::RelocationID(37673, 38627), REL::VariantOffset(0x3C0, 0x4A8, 0) };
        if (*reinterpret_cast<const std::uint8_t*>(target.address()) != 0xE8) {
            SKSE::log::warn("ProcessHitData hook skipped: no call at {:X}; punches are restored after the hit", target.offset());
            return;
        }
        if (!CallSiteChainable(target.address(), "ProcessHitData")) {
            SKSE::log::warn("ProcessHitData: punches are restored after the hit instead");
            return;
        }
        ProcessHitData::func = SKSE::GetTrampoline().write_call<5>(target.address(), ProcessHitData::thunk);
        SKSE::log::info("ProcessHitData hook installed");
    }

    void InstallFightReaction()
    {
        if (REL::Module::IsVR()) {
            SKSE::log::warn("GetFactionFightReaction hook skipped on VR (call site not verified); whipped NPCs are calmed after combat starts");
            return;
        }
        REL::Relocation<std::uintptr_t> target{ REL::RelocationID(37672, 38626), REL::VariantOffset(0x187, 0x182, 0) };
        if (*reinterpret_cast<const std::uint8_t*>(target.address()) != 0xE8) {
            SKSE::log::warn("GetFactionFightReaction hook skipped: no call at {:X}; whipped NPCs are calmed after combat starts",
                target.offset());
            return;
        }
        if (!CallSiteChainable(target.address(), "GetFactionFightReaction")) {
            SKSE::log::warn("GetFactionFightReaction: whipped NPCs are calmed after combat starts instead");
            return;
        }
        FightReaction::func = SKSE::GetTrampoline().write_call<5>(target.address(), FightReaction::thunk);
        SKSE::log::info("GetFactionFightReaction hook installed");
    }
}

void Install_Hooks()
{
    REL::Relocation<std::uintptr_t> character{ RE::VTABLE_Character[kMagicTargetVtbl] };
    AddTarget<RE::Character>::func = character.write_vfunc(kAddTargetIdx, AddTarget<RE::Character>::thunk);

    REL::Relocation<std::uintptr_t> player{ RE::VTABLE_PlayerCharacter[kMagicTargetVtbl] };
    AddTarget<RE::PlayerCharacter>::func = player.write_vfunc(kAddTargetIdx, AddTarget<RE::PlayerCharacter>::thunk);
    SKSE::log::info("MagicTarget::AddTarget hooks installed");

    REL::Relocation<std::uintptr_t> characterAv{ RE::VTABLE_Character[kActorValueOwnerVtbl] };
    ModActorValue<RE::Character>::func = characterAv.write_vfunc(kModActorValueIdx, ModActorValue<RE::Character>::thunk);
    REL::Relocation<std::uintptr_t> playerAv{ RE::VTABLE_PlayerCharacter[kActorValueOwnerVtbl] };
    ModActorValue<RE::PlayerCharacter>::func = playerAv.write_vfunc(kModActorValueIdx, ModActorValue<RE::PlayerCharacter>::thunk);
    SKSE::log::info("ActorValueOwner::ModActorValue hooks installed");

    REL::Relocation<std::uintptr_t> valueModifier{ RE::VTABLE_ValueModifierEffect[0] };
    ModifyEffectActorValue<false>::func = valueModifier.write_vfunc(kModifyEffectActorValueIdx, ModifyEffectActorValue<false>::thunk);
    REL::Relocation<std::uintptr_t> dualValueModifier{ RE::VTABLE_DualValueModifierEffect[0] };
    ModifyEffectActorValue<true>::func = dualValueModifier.write_vfunc(kModifyEffectActorValueIdx, ModifyEffectActorValue<true>::thunk);
    // Absorb Health / Vampiric Drain: AbsorbEffect has its own vtable (same ModifyActorValue), so its target tick is
    // classified by its effect (draining) too
    REL::Relocation<std::uintptr_t> absorb{ RE::VTABLE_AbsorbEffect[0] };
    ModifyEffectActorValue<false, 1>::func = absorb.write_vfunc(kModifyEffectActorValueIdx, ModifyEffectActorValue<false, 1>::thunk);
    SKSE::log::info("ValueModifierEffect::ModifyActorValue hooks installed (plain, dual and absorb{})", REL::Module::IsVR() ? ", VR: unverified" : "");

    // One allocation for both call hooks: a second AllocTrampoline that SKSE's pool can't serve makes CommonLib create
    // a new trampoline and free the first one, under a write_call already made.
    if (!REL::Module::IsVR()) {
        SKSE::AllocTrampoline(28);
    }
    InstallFightReaction();
    InstallProcessHitData();

    const bool vr = REL::Module::IsVR();
    const std::size_t handleHealthDamageIdx = vr ? kHandleHealthDamageIdxVR : kHandleHealthDamageIdx;
    REL::Relocation<std::uintptr_t> characterActor{ RE::VTABLE_Character[0] };
    HandleHealthDamage<RE::Character>::func = characterActor.write_vfunc(handleHealthDamageIdx, HandleHealthDamage<RE::Character>::thunk);
    REL::Relocation<std::uintptr_t> playerActor{ RE::VTABLE_PlayerCharacter[0] };
    HandleHealthDamage<RE::PlayerCharacter>::func = playerActor.write_vfunc(handleHealthDamageIdx, HandleHealthDamage<RE::PlayerCharacter>::thunk);
    SKSE::log::info("Actor::HandleHealthDamage hooks installed{}", vr ? " (VR, vtable slot 0x106)" : "");
}
