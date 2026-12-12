#include "StrikeChain.h"

#include "Classifier.h"
#include "InjuryConfig.h"
#include "InjuryEngine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace StrikeChain
{
    namespace
    {
        constexpr double kSwingStall = 2.0;   // no swing started for this long: send attackStart again
        constexpr double kDrawWait = 1.0;     // after a draw, before the first attackStart (one sent mid-draw is dropped)
        constexpr double kCastRepeat = 0.25;  // CastSpellImmediate period while a beam is held
        constexpr double kMaxStep = 0.5;      // longest Magicka drain step (a menu pause must not empty the bar)
        constexpr float kResumeShare = 0.5f;  // a spent caster starts again at this share of max Magicka
        constexpr double kDirectAfter = 0.6;  // no real spell tick from the torturer this long: apply the torture directly
        constexpr double kShaderEvery = 1.0;  // effect shader / hit art refresh on the victim while ticking directly
        constexpr float kDirectReachShare = 1.2f;  // direct ticks only up to reach * this
        constexpr float kDriftFactor = 2.0f;  // out of reach up to reach * this: glide in (beyond it the slot walks over)
        constexpr float kStepShare = 0.85f;   // a glide ends at reach * this ...
        constexpr float kStepMax = 55.0f;     // ... but no farther than this (units; 70 drifted out of the whip's hit
                                              // range in ~5 swings, 2026-11-29: hits stopped at 1.26 m)
        constexpr float kDriftSlack = 15.0f;  // a melee torturer pushed back past its stop by this much glides in again
                                              // before the next swing (2026-12-12: whip swings drifted Sven from 56 to
                                              // 89 units, under the 95 reach, and every swing there missed Nina)
        constexpr int kMissesToClose = 2;    // this many swings in a row without a real hit: step in closer
        constexpr float kTightenStep = 10.0f; // each step in after misses ends this much closer (units) ...
        constexpr float kStepMin = 40.0f;     // ... but never closer than this (centers; the capsules touch below it)
        constexpr float kLowShare = 0.45f;    // victim's chest node below this share of its standing height: it is low
                                              // (cowering, covering itself, kneeling): aim the swing down
        constexpr float kLowExtra = 10.0f;    // a low victim: the step in ends this much closer too
        constexpr float kMaxPitch = 1.0f;     // radians, the steepest downward aim
        constexpr float kGlideSpeed = 140.0f; // units per second (about a walk)
        constexpr double kGlideMaxStep = 0.1; // longest glide step (a hitch must not jump the torturer)
        constexpr float kArriveSlack = 3.0f;  // a glide counts as arrived this close to its stop: Distance is 3D but the
                                              // glide moves x / y only, so it creeps toward the stop and never reaches
                                              // it (2026-12-12: Sven froze at 40 units after one lash, no more swings)
        constexpr double kGlideMax = 1.5;     // a glide still short of its stop after this long swings anyway
        constexpr double kLastSwingWait = 1.5; // a capped chain ends this long after its last swing without attackStop
        constexpr auto kWorkerPeriod = std::chrono::milliseconds(100);
        constexpr auto kGlidePeriod = std::chrono::milliseconds(16);  // while a torturer glides: every frame
        constexpr const char* kAimNode = "NPC Spine2 [Spn2]";           // spells aim at the victim's chest
        constexpr const char* kLowAimNode = "NPC Pelvis [Pelv]";        // a low victim: melee aims at the pelvis
        constexpr const char* kPitchVar = "Collision_PitchMult";       // Precision's swing pitch (degrees, negative = down)
        constexpr float kMaxPitchDeg = 57.2958f;                        // kMaxPitch in degrees

        struct Chain
        {
            RE::ActorHandle victim;
            bool whip = false;
            RE::SpellItem* spell = nullptr;
            double lastSwing = 0.0;    // real time of the last attackStart
            double nextAttack = 0.0;   // send attackStart at or after this time (0 = none pending)
            std::int32_t swings = 0;
            bool casting = false;
            bool started = false;      // a spell chain cast at least once (the first cast needs no half bar)
            double lastCast = 0.0;
            double lastDrain = 0.0;
            float reach = 0.0f;        // a swing connects up to this distance (units; 0 = no check)
            bool closing = false;      // out of reach: no swing until back in reach (glide or the slot's walk)
            bool gliding = false;      // closing within kDriftFactor x reach: the chain moves the torturer in
            bool farSent = false;      // closing beyond the glide range: Injury_Engine_Close sent
            double lastGlide = 0.0;
            double glideStart = 0.0;   // real time the current glide began (kGlideMax)
            double castStart = 0.0;    // real time the current cast began
            double lastTick = 0.0;     // real time of the last real spell tick from this torturer (NoteSpellTick)
            double lastShader = 0.0;
            std::int32_t maxSwings = 0; // > 0: no swing after this many; the chain ends when the last one is over
            bool lastStopped = false;   // an attackStop came after the last capped swing
            bool swingHit = false;      // a real hit (TESHitEvent) on the victim since the last attackStart
            bool swingOpen = false;     // an attackStart was sent and its attackStop has not come yet
            std::int32_t misses = 0;    // swings in a row that ended without a real hit
            float tighten = 0.0f;       // the step in ends this much closer than the default (after misses)
            bool low = false;           // the victim was low at the last swing
            std::int32_t missStreak = 0; // swings in a row without a real hit (a step in does not reset it)
            float pitchDeg = 0.0f;      // Collision_PitchMult written for the current swing
            bool hasPitch = false;      // the torturer's graph has Collision_PitchMult (Precision's behavior patch)
            bool hitFrame = false;      // a HitFrame came since the last attackStart (diagnostics)
        };

        // Work found under g_lock and done after it: mod events and torture damage call into Papyrus and the engine.
        struct Direct
        {
            RE::ActorHandle attacker;
            RE::ActorHandle victim;
            RE::EffectSetting* mgef = nullptr;
            int source = -1;
            float secondary = 0.0f;  // dual effect: secondary AV damage for this step
            bool shader = false;
            bool melee = false;      // a missed punch / slap swing landed directly (no mgef)
        };
        struct Pending
        {
            std::vector<RE::FormID> closes;
            std::vector<Direct> directs;
        };

        std::mutex g_lock;
        std::unordered_map<RE::FormID, Chain> g_chains;
        std::vector<std::pair<RE::ActorHandle, RE::ActorHandle>> g_lashes;
        std::atomic<bool> g_taskQueued{ false };
        std::atomic<bool> g_gliding{ false };  // some torturer glides: the worker runs every frame
        // Torturers whose strikes reached the victim at least once since ResetLanded (a lash on HitFrame, a real melee
        // hit, a missed punch landed directly, a spell tick). Outlives the chain: a walk-away StopStrikes keeps it.
        std::unordered_map<RE::FormID, bool> g_landed;

        // g_lock held.
        void MarkLanded(RE::FormID id)
        {
            auto& landed = g_landed[id];
            if (!landed) {
                landed = true;
                SKSE::log::debug("strike chain {:08X}: first strike landed", id);
            }
        }

        // Form ID of the actor's running package, 0 = none (diagnostics).
        RE::FormID PackageOf(RE::Actor* a)
        {
            auto* pkg = a ? a->GetCurrentPackage() : nullptr;
            return pkg ? pkg->GetFormID() : 0;
        }

        double Now()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        RE::Actor* ActorOf(RE::FormID id)
        {
            return RE::TESForm::LookupByID<RE::Actor>(id);
        }

        void Face(RE::Actor* a, RE::Actor* victim)
        {
            const auto from = a->GetPosition();
            const auto to = victim->GetPosition();
            const float dx = to.x - from.x;
            const float dy = to.y - from.y;
            if (dx != 0.0f || dy != 0.0f) {
                a->SetHeading(std::atan2(dx, dy));  // angle z: 0 = +Y, clockwise
            }
        }

        bool Drawn(RE::Actor* a)
        {
            auto* state = a->AsActorState();
            return state && state->IsWeaponDrawn();
        }

        float Distance(RE::Actor* a, RE::Actor* victim)
        {
            return a->GetPosition().GetDistance(victim->GetPosition());
        }

        float MaxMagicka(RE::Actor* a)
        {
            return a->AsActorValueOwner()->GetPermanentActorValue(RE::ActorValue::kMagicka) +
                   a->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kMagicka);
        }

        // Height of the victim's chest node over its feet, as a share of its standing height (bound box); 1 = unknown.
        float ChestShare(RE::Actor* victim)
        {
            const float height = (victim->GetBoundMax().z - victim->GetBoundMin().z) * victim->GetScale();
            auto* root = victim->Get3D();
            auto* node = root ? root->GetObjectByName(kAimNode) : nullptr;
            if (!node || height <= 1.0f) {
                return 1.0f;
            }
            return (node->world.translate.z - victim->GetPositionZ()) / height;
        }

        // Where a glide or a step in after misses ends (units between centers).
        float StepTo(const Chain& c)
        {
            const float to = std::min(c.reach * kStepShare, kStepMax) - c.tighten - (c.low ? kLowExtra : 0.0f);
            return std::max(to, kStepMin);
        }

        // Writes the stored pitch again: Precision resets Collision_PitchMult when an attack ends and may do so before
        // the next swing's meleeAttackState rises, so the walk repeats it while a swing is open.
        void WritePitch(Chain& c, RE::Actor* a)
        {
            if (c.hasPitch) {
                a->SetGraphVariableFloat(kPitchVar, c.pitchDeg);
            }
        }

        // Precision bends a swing toward its target with the graph variable Collision_PitchMult, but only toward a
        // combat target; torture runs out of combat, so the torturer swung level over a low victim (2026-11-29). Set
        // it ourselves: degrees from the torturer's chest to the victim's aim node (the pelvis when low, else the
        // chest), negative = down, Precision's own formula. No-op when the graph lacks the variable (no Precision).
        void AimPrecision(RE::FormID id, Chain& c, RE::Actor* a, RE::Actor* victim)
        {
            float probe = 0.0f;
            c.hasPitch = a->GetGraphVariableFloat(kPitchVar, probe);
            if (!c.hasPitch) {
                return;
            }
            auto* aRoot = a->Get3D();
            auto* vRoot = victim->Get3D();
            auto* from = aRoot ? aRoot->GetObjectByName(kAimNode) : nullptr;
            auto* to = vRoot ? vRoot->GetObjectByName(c.low ? kLowAimNode : kAimNode) : nullptr;
            float deg = 0.0f;
            if (from && to) {
                const float dx = to->world.translate.x - from->world.translate.x;
                const float dy = to->world.translate.y - from->world.translate.y;
                const float dz = to->world.translate.z - from->world.translate.z;
                const float flat = std::sqrt(dx * dx + dy * dy);
                if (flat > 1.0f) {
                    deg = std::clamp(std::atan2(dz, flat) * 57.2958f, -kMaxPitchDeg, kMaxPitchDeg);
                }
            }
            if (std::fabs(deg - c.pitchDeg) >= 1.0f) {
                SKSE::log::debug("strike chain {:08X}: pitch -> {:.0f} deg (was {:.0f})", id, deg, c.pitchDeg);
            }
            c.pitchDeg = deg;
            WritePitch(c, a);
        }

        // A low victim (crouched, covering itself): pitch the torturer down at its pelvis for the swing; else level.
        void AimSwing(RE::FormID id, Chain& c, RE::Actor* a, RE::Actor* victim)
        {
            const float share = ChestShare(victim);
            const bool low = share < kLowShare;
            if (low != c.low) {
                SKSE::log::debug("strike chain {:08X}: victim {:08X} {} (chest at {:.2f} of its height)", id,
                    victim->GetFormID(), low ? "is low, aiming down" : "stands, aiming level", share);
            }
            c.low = low;
            float pitch = 0.0f;
            if (low) {
                auto* root = victim->Get3D();
                if (auto* node = root ? root->GetObjectByName(kLowAimNode) : nullptr) {
                    const auto from = a->GetPosition();
                    const float eye = (a->GetBoundMax().z - a->GetBoundMin().z) * a->GetScale() * 0.8f;
                    const float dx = node->world.translate.x - from.x;
                    const float dy = node->world.translate.y - from.y;
                    const float dz = node->world.translate.z - (from.z + eye);
                    const float flat = std::sqrt(dx * dx + dy * dy);
                    if (flat > 1.0f) {
                        pitch = std::clamp(std::atan2(-dz, flat), 0.0f, kMaxPitch);  // positive looks down
                    }
                }
            }
            a->SetLooking(pitch);
            AimPrecision(id, c, a, victim);
        }

        // Game thread, g_lock held. False when the chain should end.
        bool Attack(RE::FormID id, Chain& c, RE::Actor* a, RE::Actor* victim, double now, const char* why)
        {
            if (const float d = Distance(a, victim); c.reach > 0.0f && d > c.reach) {
                if (!c.closing) {
                    c.closing = true;
                    c.gliding = false;
                    c.farSent = false;
                    const auto pa = a->GetPosition();
                    const auto pv = victim->GetPosition();
                    SKSE::log::debug("strike chain {:08X}: out of reach {:.0f} > {:.0f} ({}) torturer {:.0f},{:.0f} victim {:.0f},{:.0f}",
                        id, d, c.reach, why, pa.x, pa.y, pv.x, pv.y);
                }
                c.nextAttack = 0.0;
                return true;
            }
            // in reach, but pushed back from the stop (each whip swing moves the torturer back): step in first; not right
            // after a glide ("in reach" from Close), which may have timed out short of its stop (blocked)
            if (const float d = Distance(a, victim); !c.spell && c.reach > 0.0f && std::strcmp(why, "in reach") != 0 &&
                                                     d > StepTo(c) + kDriftSlack) {
                c.closing = true;
                c.gliding = true;
                c.farSent = false;
                c.lastGlide = now;
                c.glideStart = now;
                c.nextAttack = 0.0;
                SKSE::log::debug("strike chain {:08X}: drifted to {:.0f} ({}), stepping in to {:.0f}", id, d, why, StepTo(c));
                return true;
            }
            if (!Drawn(a)) {
                a->DrawWeaponMagicHands(true);
                c.nextAttack = now + kDrawWait;
                c.lastSwing = now;  // the stall clock waits for the draw too
                SKSE::log::debug("strike chain {:08X}: draw ({}) package:{:08X}", id, why, PackageOf(a));
                return true;
            }
            Face(a, victim);
            AimSwing(id, c, a, victim);
            a->NotifyAnimationGraph("attackStart");
            c.swings += 1;
            c.swingHit = false;
            c.swingOpen = true;
            c.hitFrame = false;
            const double gap = c.lastSwing > 0.0 ? now - c.lastSwing : 0.0;
            c.lastSwing = now;
            c.nextAttack = 0.0;
            SKSE::log::debug("strike chain: swing {} {:08X} -> {:08X} gap:{:.2f}s ({})", c.swings, id,
                victim->GetFormID(), gap, why);
            return true;
        }

        // Game thread, g_lock held. Closing in: swing once within the glide's end (or back in reach without a glide);
        // up to kDriftFactor x reach glide straight at the victim; farther, ask the slot to walk over (once).
        void Close(RE::FormID id, Chain& c, RE::Actor* a, RE::Actor* victim, double now, Pending& pending)
        {
            const float d = Distance(a, victim);
            const float stepTo = StepTo(c);
            const bool timedOut = c.gliding && now - c.glideStart >= kGlideMax;
            if (d <= stepTo + kArriveSlack || (!c.gliding && d <= c.reach) || timedOut) {
                if (c.gliding) {
                    if (timedOut && d > stepTo + kArriveSlack) {
                        SKSE::log::debug("strike chain {:08X}: step in ended at {:.0f} (timeout, stop {:.0f})", id, d, stepTo);
                    } else {
                        SKSE::log::debug("strike chain {:08X}: stepped in to {:.0f}", id, d);
                    }
                }
                c.closing = false;
                c.gliding = false;
                c.farSent = false;
                Attack(id, c, a, victim, now, "in reach");
                return;
            }
            if (d <= c.reach * kDriftFactor) {
                if (!c.gliding) {
                    c.gliding = true;
                    c.farSent = false;
                    c.lastGlide = now;
                    c.glideStart = now;
                    SKSE::log::debug("strike chain {:08X}: stepping in {:.0f} -> {:.0f}", id, d, stepTo);
                }
                const float dt = static_cast<float>(std::clamp(now - c.lastGlide, 0.0, kGlideMaxStep));
                c.lastGlide = now;
                const float move = std::min(kGlideSpeed * dt, d - stepTo);
                auto pos = a->GetPosition();
                const auto to = victim->GetPosition();
                const float dx = to.x - pos.x;
                const float dy = to.y - pos.y;
                const float flat = std::sqrt(dx * dx + dy * dy);
                if (move > 0.0f && flat > 1.0f) {
                    pos.x += dx / flat * move;
                    pos.y += dy / flat * move;
                    a->SetPosition(pos, true);
                }
                Face(a, victim);
                return;
            }
            c.gliding = false;
            if (!c.farSent) {
                c.farSent = true;
                pending.closes.push_back(id);
                SKSE::log::debug("strike chain {:08X}: too far to step in {:.0f} > {:.0f}, the slot walks over", id, d,
                    c.reach * kDriftFactor);
            }
        }

        // Where a spell aims on the victim: the chest node, else 60% of its height.
        RE::NiPoint3 AimPoint(RE::Actor* victim)
        {
            if (auto* root = victim->Get3D()) {
                if (auto* node = root->GetObjectByName(kAimNode)) {
                    return node->world.translate;
                }
            }
            auto pos = victim->GetPosition();
            pos.z += (victim->GetBoundMax().z - victim->GetBoundMin().z) * 0.6f;
            return pos;
        }

        // Launches the spell's projectile from a's right-hand magic node straight at the victim's chest. False when
        // a has no hand node or the spell no projectile (the caller casts the plain way then).
        bool LaunchAimed(RE::FormID id, RE::Actor* a, RE::Actor* victim, RE::SpellItem* spell, bool log)
        {
            auto* caster = a->GetMagicCaster(RE::MagicSystem::CastingSource::kRightHand);
            auto* node = caster ? caster->GetMagicNode() : nullptr;
            auto* mgef = spell->GetAVEffect();
            if (!node || !mgef || !mgef->data.projectileBase) {
                return false;
            }
            const RE::NiPoint3 origin = node->world.translate;
            const RE::NiPoint3 target = AimPoint(victim);
            const float dx = target.x - origin.x;
            const float dy = target.y - origin.y;
            const float dz = target.z - origin.z;
            const float flat = std::sqrt(dx * dx + dy * dy);
            if (flat < 1.0f) {
                return false;
            }
            // angle x = pitch, positive looks down; angle z = heading, 0 = +Y, clockwise
            RE::Projectile::ProjectileRot rot{ std::atan2(-dz, flat), std::atan2(dx, dy) };
            RE::Projectile::LaunchData data(a, origin, rot, spell);
            data.castingSource = RE::MagicSystem::CastingSource::kRightHand;
            data.desiredTarget = victim;
            RE::ProjectileHandle handle;
            RE::Projectile::Launch(&handle, data);
            if (log) {
                SKSE::log::debug("strike chain {:08X}: aimed {:08X} from {:.0f},{:.0f},{:.0f} at {:.0f},{:.0f},{:.0f} pitch:{:.1f} heading:{:.1f}",
                    id, spell->GetFormID(), origin.x, origin.y, origin.z, target.x, target.y, target.z,
                    rot.x * 57.2958f, rot.z * 57.2958f);
            }
            return true;
        }

        void StopCast(RE::FormID id, Chain& c, RE::Actor* a, const char* why)
        {
            if (!c.casting) {
                return;
            }
            c.casting = false;
            a->InterruptCast(false);
            a->NotifyAnimationGraph("InterruptCast");
            SKSE::log::debug("strike chain {:08X}: cast stopped ({})", id, why);
        }

        // Game thread, g_lock held.
        void SpellStep(RE::FormID id, Chain& c, RE::Actor* a, RE::Actor* victim, double now, Pending& pending)
        {
            auto* av = a->AsActorValueOwner();
            const float magicka = av->GetActorValue(RE::ActorValue::kMagicka);
            const float cost = std::max(c.spell->CalculateMagickaCost(a), 0.0f);  // per second for concentration
            if (!c.casting) {
                const float maxMagicka = MaxMagicka(a);
                const bool ready = c.started ? magicka >= maxMagicka * kResumeShare : magicka >= cost;
                if (!ready) {
                    return;
                }
                if (!Drawn(a)) {
                    a->DrawWeaponMagicHands(true);
                    return;  // the next step casts once the hands are up
                }
                c.casting = true;
                c.started = true;
                c.lastCast = 0.0;
                c.lastDrain = now;
                c.castStart = now;
                Face(a, victim);
                a->NotifyAnimationGraph("BeginCastRight");
                const auto* effect = c.spell->GetCostliestEffectItem();
                SKSE::log::debug("strike chain {:08X}: cast {:08X} on {:08X} magicka:{:.0f}/{:.0f} cost:{:.1f}/s magnitude:{:.1f}", id,
                    c.spell->GetFormID(), victim->GetFormID(), magicka, maxMagicka, cost, effect ? effect->effectItem.magnitude : 0.0f);
            }
            const double step = std::min(now - c.lastDrain, kMaxStep);
            c.lastDrain = now;
            const float drain = cost * static_cast<float>(step);
            if (drain > 0.0f) {
                if (magicka < drain) {
                    StopCast(id, c, a, "out of magicka");
                    return;
                }
                av->DamageActorValue(RE::ActorValue::kMagicka, drain);
            }
            if (now - c.lastCast >= kCastRepeat) {
                c.lastCast = now;
                Face(a, victim);
                // log the aim on the cast's first launch only
                if (!LaunchAimed(id, a, victim, c.spell, now - c.castStart < kCastRepeat)) {
                    auto* caster = a->GetMagicCaster(RE::MagicSystem::CastingSource::kRightHand);
                    if (!caster) {
                        caster = a->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
                    }
                    if (caster) {
                        caster->CastSpellImmediate(c.spell, false, victim, 1.0f, false, 0.0f, a);
                    }
                }
                // the projectile may land nothing: without a real tick, land the torture the way the effect hook does
                auto* effect = c.spell->GetCostliestEffectItem();
                auto* mgef = effect ? effect->baseEffect : nullptr;
                if (mgef && now - c.castStart >= kDirectAfter && now - c.lastTick >= kDirectAfter &&
                    Distance(a, victim) <= c.reach * kDirectReachShare) {
                    Direct d;
                    d.attacker = a->GetHandle();
                    d.victim = victim->GetHandle();
                    d.mgef = mgef;
                    d.source = Classifier::TortureSourceOfEffect(mgef);
                    if (mgef->GetArchetype() == RE::EffectArchetypes::ArchetypeID::kDualValueModifier &&
                        mgef->data.secondaryAV != RE::ActorValue::kNone && mgef->data.secondaryAV != RE::ActorValue::kHealth) {
                        d.secondary = effect->effectItem.magnitude * static_cast<float>(kCastRepeat) * mgef->data.secondAVWeight;
                    }
                    d.shader = now - c.lastShader >= kShaderEvery;
                    if (d.shader) {
                        c.lastShader = now;
                    }
                    if (d.source >= 0) {
                        pending.directs.push_back(d);
                    }
                }
            }
        }

        // After g_lock: the close events (Papyrus steps the torturer in) and the direct spell ticks.
        void Flush(const Pending& pending)
        {
            if (!pending.closes.empty()) {
                if (auto* source = SKSE::GetModCallbackEventSource()) {
                    for (const RE::FormID id : pending.closes) {
                        if (auto* a = ActorOf(id)) {
                            SKSE::ModCallbackEvent event{ "Injury_Engine_Close", "", 0.0f, a };
                            source->SendEvent(&event);
                        }
                    }
                }
            }
            for (const auto& d : pending.directs) {
                auto attackerPtr = d.attacker.get();
                auto victimPtr = d.victim.get();
                auto* a = attackerPtr.get();
                auto* victim = victimPtr.get();
                if (!a || !victim || victim->IsDead()) {
                    continue;
                }
                Classifier::MarkQuiet(victim);
                Classifier::NoteCalm(victim, a);
                {
                    std::lock_guard lock(g_lock);
                    MarkLanded(a->GetFormID());
                }
                if (d.melee) {
                    // a missed punch / slap: one melee torture hit (hook.points_per_hit points), like a real one
                    InjuryEngine::OnDamage(victim, a, 1.0f, d.source, true);
                    continue;
                }
                // spell torture lands hook.points_per_second points per real second whatever the amount
                InjuryEngine::OnDamage(victim, a, 1.0f, d.source, false);
                if (d.secondary > 0.0f) {
                    victim->AsActorValueOwner()->DamageActorValue(d.mgef->data.secondaryAV, d.secondary);
                }
                if (d.shader) {
                    if (d.mgef->data.effectShader) {
                        victim->ApplyEffectShader(d.mgef->data.effectShader, static_cast<float>(kShaderEvery) + 0.2f);
                    }
                    if (d.mgef->data.hitEffectArt) {
                        victim->ApplyArtObject(d.mgef->data.hitEffectArt, static_cast<float>(kShaderEvery) + 0.2f);
                    }
                    SKSE::log::debug("strike chain {:08X}: direct tick {} on {:08X}", a->GetFormID(),
                        InjuryEngine::SourceId(d.source), victim->GetFormID());
                }
            }
        }

        void DropSink(RE::Actor* a);  // after Sink

        // g_lock held, a melee swing just ended. kMissesToClose swings in a row without a real hit: the next walk
        // glides the torturer in to a closer stop (whip swings push the torturer back, and a low victim sits under
        // the swing's arc; 2026-11-29 hits stopped at 1.26 m while the swings went on).
        // Returns true when the missed swing should be landed directly (LandMissedSwing, after g_lock): a punch or slap
        // (the whip lands on HitFrame without contact) that missed kMissesToClose or more times in a row within reach.
        // Precision decides melee contact by the fist capsule touching the ragdoll, which a cowering or kneeling pose
        // can dodge whatever the pitch, and its teammate filter drops every follower <-> follower / player contact.
        // A whip swing counts as a hit only on real contact with the victim: its HitFrame lash lands either way, but a
        // HitFrame is no contact (2026-12-12: the whip swung over a ducking Nina and the step in never came).
        bool NoteSwingEnd(RE::FormID id, Chain& c)
        {
            if (c.swingHit) {
                c.misses = 0;
                c.missStreak = 0;
                return false;
            }
            c.missStreak += 1;
            auto* a = ActorOf(id);
            auto victimPtr = c.victim.get();
            auto* victim = victimPtr.get();
            const bool land = !c.whip && !c.spell && c.missStreak >= kMissesToClose && a && victim &&
                              (c.reach <= 0.0f || Distance(a, victim) <= c.reach);
            c.misses += 1;
            if (c.misses < kMissesToClose || c.reach <= 0.0f) {
                return land;
            }
            c.misses = 0;
            if (StepTo(c) > kStepMin) {
                c.tighten += kTightenStep;
            }
            if (!a || !victim) {
                return land;
            }
            const float d = Distance(a, victim);
            const float to = StepTo(c);
            SKSE::log::debug("strike chain {:08X}: {} swings missed at {:.0f}, stepping in to {:.0f}", id, kMissesToClose, d, to);
            if (d > to) {
                c.closing = true;
                c.gliding = true;
                c.farSent = false;
                c.lastGlide = Now();
                c.glideStart = c.lastGlide;
            }
            return land;
        }

        // Game thread, after g_lock: a punch / slap swing that missed lands as the torture hit it would have made
        // (the attacker's weapon in the right hand, DOM's slap, or fists; ClassifyMelee picks the torture source).
        void LandMissedSwing(RE::FormID id, RE::ActorHandle victimHandle, std::int32_t swing, std::int32_t streak)
        {
            auto* a = ActorOf(id);
            auto victimPtr = victimHandle.get();
            auto* victim = victimPtr.get();
            if (!a || !victim || victim->IsDead()) {
                return;
            }
            const auto* equipped = a->GetEquippedObject(false);
            const auto* weapon = equipped ? equipped->As<RE::TESObjectWEAP>() : nullptr;
            const int source = Classifier::ClassifyMelee(victim, a, weapon);
            const auto* conf = source >= 0 ? InjuryConfig::Find(source) : nullptr;
            if (!conf || !conf->IsTorture()) {
                SKSE::log::debug("strike chain {:08X}: swing {} missed (streak {}), no torture source to land ({})", id, swing, streak, source);
                return;
            }
            SKSE::log::debug("strike chain {:08X}: swing {} missed (streak {}), landing {} directly on {:08X}", id, swing, streak,
                InjuryEngine::SourceId(source), victim->GetFormID());
            Pending pending;
            Direct d;
            d.attacker = a->GetHandle();
            d.victim = victimHandle;
            d.source = source;
            d.melee = true;
            pending.directs.push_back(d);
            Flush(pending);
        }

        // Game thread: one pass over every chain.
        void Walk()
        {
            g_taskQueued = false;
            if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
                std::lock_guard lock(g_lock);
                for (auto& [id, c] : g_chains) {
                    c.lastDrain = Now();  // no drain for the paused time
                }
                return;
            }
            Pending pending;
            bool gliding = false;
            {
            std::lock_guard lock(g_lock);
            const double now = Now();
            for (auto it = g_chains.begin(); it != g_chains.end();) {
                const RE::FormID id = it->first;
                Chain& c = it->second;
                auto* a = ActorOf(id);
                auto victimPtr = c.victim.get();
                auto* victim = victimPtr.get();
                if (!a || !victim || a->IsDead() || victim->IsDead() || !a->Is3DLoaded() || !victim->Is3DLoaded()) {
                    if (a && c.casting) {
                        StopCast(id, c, a, "gone");
                    }
                    SKSE::log::debug("strike chain {:08X}: ended (actor gone or dead)", id);
                    it = g_chains.erase(it);
                    continue;
                }
                if (!c.spell && c.swingOpen) {
                    WritePitch(c, a);
                }
                if (!c.spell && c.maxSwings > 0 && c.swings >= c.maxSwings) {
                    if (c.lastStopped || now - c.lastSwing >= kLastSwingWait) {
                        DropSink(a);
                        SKSE::log::debug("strike chain {:08X}: done after {} swings ({})", id, c.swings,
                            c.lastStopped ? "attackStop" : "timeout");
                        it = g_chains.erase(it);
                        continue;
                    }
                } else if (c.spell) {
                    SpellStep(id, c, a, victim, now, pending);
                } else if (c.closing) {
                    Close(id, c, a, victim, now, pending);
                    gliding = gliding || c.gliding;
                } else if (c.nextAttack > 0.0 && now >= c.nextAttack) {
                    Attack(id, c, a, victim, now, c.swings == 0 ? "first" : "next");
                } else if (now - c.lastSwing >= kSwingStall) {
                    Attack(id, c, a, victim, now, "stall");
                }
                ++it;
            }
            }
            g_gliding = gliding;
            Flush(pending);
        }

        void QueueWalk()
        {
            bool expected = false;
            if (!g_taskQueued.compare_exchange_strong(expected, true)) {
                return;  // one pass already waiting
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([]() { Walk(); });
            } else {
                g_taskQueued = false;
            }
        }

        void Worker()
        {
            for (;;) {
                std::this_thread::sleep_for(g_gliding ? kGlidePeriod : kWorkerPeriod);
                bool any = false;
                {
                    std::lock_guard lock(g_lock);
                    any = !g_chains.empty();
                }
                if (any) {
                    QueueWalk();
                }
            }
        }

        void NotifyLash()
        {
            if (auto* source = SKSE::GetModCallbackEventSource()) {
                SKSE::ModCallbackEvent event{ "Injury_Engine_Lash", "", 0.0f, nullptr };
                source->SendEvent(&event);
            }
        }

        class Sink final : public RE::BSTEventSink<RE::BSAnimationGraphEvent>
        {
        public:
            static Sink* Get()
            {
                static Sink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::BSAnimationGraphEvent* a_event,
                RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override
            {
                if (!a_event || !a_event->holder || a_event->tag.empty()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const char* tag = a_event->tag.c_str();
                const bool stop = _stricmp(tag, "attackStop") == 0;
                const bool hit = !stop && _stricmp(tag, "HitFrame") == 0;
                const RE::FormID id = a_event->holder->GetFormID();
                if (!stop && !hit) {
                    // diagnostics (2026-12-12: a townsperson sheathed the lent whip between swings): who puts the
                    // weapon away, and when against the open swing
                    if (_stricmp(tag, "weaponSheathe") == 0 || _stricmp(tag, "WeapEquip_Out") == 0 ||
                        _stricmp(tag, "Unequip") == 0 || _stricmp(tag, "weaponDraw") == 0) {
                        std::lock_guard lock(g_lock);
                        if (auto it = g_chains.find(id); it != g_chains.end() && !it->second.spell) {
                            SKSE::log::debug("strike chain {:08X}: graph {} (swing open:{}, {:.2f}s since attackStart)", id,
                                tag, it->second.swingOpen, Now() - it->second.lastSwing);
                        }
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                // graph events can come off the main thread: only touch the game on a task
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([id, stop]() {
                        bool lash = false;
                        bool land = false;
                        RE::ActorHandle landVictim;
                        std::int32_t landSwing = 0;
                        std::int32_t landStreak = 0;
                        {
                            std::lock_guard lock(g_lock);
                            auto it = g_chains.find(id);
                            if (it == g_chains.end() || it->second.spell) {
                                return;
                            }
                            Chain& c = it->second;
                            if (stop) {
                                if (c.swingOpen) {
                                    SKSE::log::debug("strike chain {:08X}: swing {} ended after {:.2f}s, {}", id, c.swings,
                                        Now() - c.lastSwing, c.hitFrame ? "HitFrame" : "no HitFrame");
                                    c.swingOpen = false;
                                    land = NoteSwingEnd(id, c);
                                    landVictim = c.victim;
                                    landSwing = c.swings;
                                    landStreak = c.missStreak;
                                }
                                c.nextAttack = Now();  // the walk swings again at once
                                if (c.maxSwings > 0 && c.swings >= c.maxSwings) {
                                    c.lastStopped = true;  // the walk ends a capped chain
                                }
                            } else {
                                c.hitFrame = true;
                            }
                            if (!stop && c.whip) {
                                MarkLanded(id);
                                auto* a = ActorOf(id);
                                if (a) {
                                    g_lashes.emplace_back(a->GetHandle(), c.victim);
                                    lash = true;
                                }
                            }
                        }
                        if (land) {
                            LandMissedSwing(id, landVictim, landSwing, landStreak);
                        }
                        if (stop) {
                            Walk();
                        } else if (lash) {
                            NotifyLash();
                        }
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        void DropSink(RE::Actor* a)
        {
            a->RemoveAnimationGraphEventSink(Sink::Get());
        }
    }

    void Init()
    {
        static bool started = false;
        if (started) {
            return;
        }
        started = true;
        std::thread(Worker).detach();
    }

    void Reset()
    {
        std::lock_guard lock(g_lock);
        for (const auto& [id, c] : g_chains) {
            if (auto* a = ActorOf(id)) {
                a->RemoveAnimationGraphEventSink(Sink::Get());
            }
        }
        g_chains.clear();
        g_lashes.clear();
        g_landed.clear();
        g_gliding = false;
    }

    void Start(RE::Actor* attacker, RE::Actor* victim, bool whip, RE::SpellItem* spell, float reach, std::int32_t maxSwings)
    {
        if (!attacker || !victim || attacker == victim) {
            return;
        }
        const RE::FormID id = attacker->GetFormID();
        const RE::ActorHandle victimHandle = victim->GetHandle();
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) {
            return;
        }
        tasks->AddTask([id, victimHandle, whip, spell, reach, maxSwings]() {
            auto* a = ActorOf(id);
            if (!a) {
                return;
            }
            // after a 3D reload the graph is new and has no sink; adding twice is ignored by the event source
            a->AddAnimationGraphEventSink(Sink::Get());
            std::lock_guard lock(g_lock);
            auto it = g_chains.find(id);
            if (it != g_chains.end() && it->second.victim == victimHandle && it->second.spell == spell &&
                it->second.whip == whip) {
                it->second.reach = reach;
                return;  // running
            }
            if (it != g_chains.end() && it->second.casting) {
                StopCast(id, it->second, a, "restart");
            }
            Chain c;
            c.victim = victimHandle;
            c.whip = whip;
            c.spell = spell;
            c.lastSwing = Now();
            c.nextAttack = spell ? 0.0 : Now();
            c.lastDrain = Now();
            c.reach = reach;
            c.maxSwings = spell ? 0 : std::max(maxSwings, 0);
            g_chains[id] = c;
            SKSE::log::debug("strike chain {:08X}: start whip:{} spell:{:08X} reach:{:.0f} max swings:{}", id, whip,
                spell ? spell->GetFormID() : 0, reach, c.maxSwings);
        });
        QueueWalk();
    }

    void Stop(RE::Actor* attacker)
    {
        if (!attacker) {
            return;
        }
        const RE::FormID id = attacker->GetFormID();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([id]() {
                auto* a = ActorOf(id);
                std::lock_guard lock(g_lock);
                auto it = g_chains.find(id);
                if (it == g_chains.end()) {
                    return;
                }
                if (a) {
                    StopCast(id, it->second, a, "stop");
                    if (it->second.low) {
                        a->SetLooking(0.0f);  // level again after aiming down at a low victim
                    }
                    if (it->second.hasPitch) {
                        a->SetGraphVariableFloat(kPitchVar, 0.0f);
                    }
                    a->RemoveAnimationGraphEventSink(Sink::Get());
                }
                SKSE::log::debug("strike chain {:08X}: stop after {} swings", id, it->second.swings);
                g_chains.erase(it);
                // lashes already queued for this attacker stay; Papyrus drops them once in_action is unset
            });
        }
    }

    void NoteMeleeHit(RE::FormID attacker, RE::FormID victim)
    {
        std::lock_guard lock(g_lock);
        auto it = g_chains.find(attacker);
        if (it == g_chains.end() || it->second.spell) {
            return;
        }
        auto v = it->second.victim.get();
        if (v && v->GetFormID() == victim) {
            MarkLanded(attacker);
            it->second.swingHit = true;
            it->second.misses = 0;
            it->second.missStreak = 0;
        }
    }

    void NoteSpellTick(RE::Actor* caster)
    {
        if (!caster) {
            return;
        }
        std::lock_guard lock(g_lock);
        if (auto it = g_chains.find(caster->GetFormID()); it != g_chains.end() && it->second.spell) {
            MarkLanded(caster->GetFormID());
            it->second.lastTick = Now();
        }
    }

    void ResetLanded(RE::Actor* attacker)
    {
        if (!attacker) {
            return;
        }
        std::lock_guard lock(g_lock);
        g_landed.erase(attacker->GetFormID());
    }

    bool HasLanded(RE::Actor* attacker)
    {
        if (!attacker) {
            return false;
        }
        std::lock_guard lock(g_lock);
        auto it = g_landed.find(attacker->GetFormID());
        return it != g_landed.end() && it->second;
    }

    bool IsStriking(RE::Actor* attacker)
    {
        if (!attacker) {
            return false;
        }
        std::lock_guard lock(g_lock);
        return g_chains.contains(attacker->GetFormID());
    }

    std::int32_t SwingCount(RE::Actor* attacker)
    {
        if (!attacker) {
            return 0;
        }
        std::lock_guard lock(g_lock);
        auto it = g_chains.find(attacker->GetFormID());
        return it == g_chains.end() ? 0 : it->second.swings;
    }

    std::vector<RE::Actor*> TakeLashes()
    {
        std::vector<std::pair<RE::ActorHandle, RE::ActorHandle>> taken;
        {
            std::lock_guard lock(g_lock);
            taken.swap(g_lashes);
        }
        std::vector<RE::Actor*> out;
        for (const auto& [attacker, victim] : taken) {
            auto a = attacker.get();
            auto v = victim.get();
            if (a && v) {
                out.push_back(a.get());
                out.push_back(v.get());
            }
        }
        return out;
    }
}
