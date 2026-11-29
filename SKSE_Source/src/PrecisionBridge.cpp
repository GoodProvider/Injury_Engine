#include "PrecisionBridge.h"

#include "Classifier.h"
#include "InjuryEngine.h"
#include "PrecisionAPI.h"
#include "StrikeChain.h"

#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace PrecisionBridge
{
    namespace
    {
        struct Stash
        {
            int part = -1;
            double time = 0.0;
        };

        std::mutex g_lock;
        std::unordered_map<std::uint64_t, Stash> g_stash;  // (victim << 32 | attacker) -> last struck part
        std::unordered_map<std::uint64_t, Stash> g_projStash;  // (victim << 32 | shooter) -> last projectile impact part
        std::unordered_map<std::uint64_t, double> g_capsuleLog;  // (victim << 32 | shooter) -> last "no part" log line
        PRECISION_API::IVPrecision4* g_api = nullptr;

        double Now()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        // Seconds of running play: game time over the timescale. Stops in menus and on pause, so a spell's ticks
        // that resume after a pause still find their impact (steady_clock counted the pause and aged it out).
        double GameSeconds()
        {
            const auto* cal = RE::Calendar::GetSingleton();
            const float timescale = cal ? cal->GetTimescale() : 0.0f;
            if (timescale <= 0.0f) {
                return Now();
            }
            return static_cast<double>(cal->GetCurrentGameTime()) * 86400.0 / static_cast<double>(timescale);
        }

        std::uint64_t Key(RE::FormID victim, RE::FormID attacker)
        {
            return (static_cast<std::uint64_t>(victim) << 32) | attacker;
        }

        // Precision's own helper (Offsets.h): the scene node a collidable belongs to.
        RE::NiAVObject* NodeOf(const RE::hkpCollidable* collidable)
        {
            using func_t = RE::NiAVObject* (*)(const RE::hkpCollidable*);
            static REL::Relocation<func_t> func{ REL::RelocationID(76160, 77988) };
            return collidable ? func(collidable) : nullptr;
        }

        // The attacker stands behind the victim: victim -> attacker points away from the victim's facing.
        bool FromBehind(RE::Actor* victim, RE::Actor* attacker)
        {
            if (!attacker) {
                return false;
            }
            const auto v = victim->GetPosition();
            const auto a = attacker->GetPosition();
            const float dx = a.x - v.x;
            const float dy = a.y - v.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1.0f) {
                return false;
            }
            const float heading = victim->GetAngleZ();  // 0 = +Y, clockwise
            const float fx = std::sin(heading);
            const float fy = std::cos(heading);
            return (dx * fx + dy * fy) / len < -0.5f;  // more than 120 degrees off the facing
        }

        // Front / back from a projectile's travel direction: flying the way the victim faces = it struck the back.
        bool FromBehindDir(RE::Actor* victim, const RE::NiPoint3& velocity)
        {
            const float len = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
            if (len < 1.0f) {
                return false;
            }
            const float heading = victim->GetAngleZ();
            const float fx = std::sin(heading);
            const float fy = std::cos(heading);
            // victim -> shooter is -velocity; more than 120 degrees off the facing = behind (same rule as FromBehind)
            return (-velocity.x * fx - velocity.y * fy) / len < -0.5f;
        }

        PRECISION_API::PreHitCallbackReturn OnPreHit(const PRECISION_API::PrecisionHitData& d)
        {
            PRECISION_API::PreHitCallbackReturn ret;  // never cancels, no modifiers
            auto* victim = d.target ? d.target->As<RE::Actor>() : nullptr;
            if (!victim || victim->IsDead() || !d.hitRigidBody) {
                return ret;
            }
            RE::hkpRigidBody* body = d.hitRigidBody;
            if (g_api) {
                if (auto* original = g_api->GetOriginalFromClone(victim->GetHandle(), body)) {
                    body = original;
                }
            }
            RE::NiAVObject* node = NodeOf(body->GetCollidable());
            if (node && g_api) {
                if (auto* original = g_api->GetOriginalFromClone(victim->GetHandle(), node)) {
                    node = original;
                }
            }
            const bool behind = FromBehind(victim, d.attacker);
            std::string matched;
            const int part = InjuryEngine::PartForNode(victim, node, behind, &matched);
            SKSE::log::debug("precision hit {:08X} by {:08X}: node '{}' -> part {} via '{}' ({})", victim->GetFormID(),
                d.attacker ? d.attacker->GetFormID() : 0, node && node->name.c_str() ? node->name.c_str() : "?",
                part >= 0 ? InjuryEngine::PartNameFor(victim, part) : std::string("none"), matched, behind ? "back" : "front");
            if (part < 0) {
                return ret;
            }
            std::lock_guard lock(g_lock);
            if (g_stash.size() > 256) {
                g_stash.clear();
            }
            g_stash[Key(victim->GetFormID(), d.attacker ? d.attacker->GetFormID() : 0)] = { part, Now() };
            return ret;
        }
    }

    namespace
    {
        // A projectile struck a reference: under Accurate Projectile Collision the collidable is a Precision clone of
        // the struck bone; without it, the character controller (no bone, nothing stashed). Read only; the damage
        // follows in HandleHealthDamage (arrows, spell ticks).
        // Design: notes/SkyrimSE_AccurateProjectileCollision/body-part-detection.md.
        void NoteImpact(RE::Projectile* projectile, RE::TESObjectREFR* ref, const RE::NiPoint3& velocity, RE::hkpCollidable* collidable)
        {
            auto* victim = ref ? ref->As<RE::Actor>() : nullptr;
            if (!victim || victim->IsDead() || !projectile) {
                return;
            }
            auto& runtime = projectile->GetProjectileRuntimeData();
            auto shooterRef = runtime.shooter.get();
            auto* shooter = shooterRef ? shooterRef->As<RE::Actor>() : nullptr;
            if (!shooter || shooter == victim) {
                return;
            }
            // torture spells from a running torture: the strike chain always aims at Spine2, so part_weights stay in
            // charge. A free cast (the player aiming Torture Frostbite) lands where it struck, like any spell.
            if (runtime.spell && Classifier::TortureSourceOfSpell(runtime.spell) >= 0 && StrikeChain::IsStriking(shooter)) {
                return;
            }
            const bool arrow = projectile->Is(RE::FormType::ProjectileArrow);
            const RE::FormID form = runtime.spell ? runtime.spell->GetFormID() : (runtime.ammoSource ? runtime.ammoSource->GetFormID() : 0);
            RE::NiAVObject* node = collidable ? NodeOf(collidable) : nullptr;
            if (node && g_api) {
                if (auto* original = g_api->GetOriginalFromClone(victim->GetHandle(), node)) {
                    node = original;
                }
            }
            const bool behind = FromBehindDir(victim, velocity);
            std::string matched;
            const int part = node ? InjuryEngine::PartForNode(victim, node, behind, &matched) : -1;
            const char* nodeName = node && node->name.c_str() ? node->name.c_str() : "none";
            const auto key = Key(victim->GetFormID(), shooter->GetFormID());
            const double now = Now();
            std::lock_guard lock(g_lock);
            if (part < 0) {
                // the capsule (no Accurate Projectile Collision) or an unmapped bone: once a second per pair
                if (g_capsuleLog.size() > 256) {
                    g_capsuleLog.clear();
                }
                auto& last = g_capsuleLog[key];
                if (now - last >= 1.0) {
                    last = now;
                    SKSE::log::debug("projectile impact {:08X} by {:08X} ({} {:08X}): capsule / no part (node '{}')", victim->GetFormID(),
                        shooter->GetFormID(), arrow ? "arrow" : "spell", form, nodeName);
                }
                return;
            }
            SKSE::log::debug("projectile impact {:08X} by {:08X} ({} {:08X}): node '{}' -> part {} via '{}' ({})", victim->GetFormID(),
                shooter->GetFormID(), arrow ? "arrow" : "spell", form, nodeName, InjuryEngine::PartNameFor(victim, part), matched,
                behind ? "back" : "front");
            if (g_projStash.size() > 256) {
                g_projStash.clear();
            }
            g_projStash[key] = { part, GameSeconds() };  // aged in running play, not wall time
        }

        // Projectile::AddImpact (vfunc 0xBD on SE / AE), one thunk per projectile class.
        // CommonLib declares it void, but the game returns the new ImpactData*, and the caller writes to it
        // (impact->unk48 = 1). Dropping the return crashed on the first arrow into an actor (2026-11-29).
        template <std::size_t N>
        struct AddImpact
        {
            static RE::Projectile::ImpactData* thunk(RE::Projectile* a_this, RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_targetLoc,
                const RE::NiPoint3& a_velocity, RE::hkpCollidable* a_collidable, std::int32_t a_arg6, std::uint32_t a_arg7)
            {
                auto* impact = func(a_this, a_ref, a_targetLoc, a_velocity, a_collidable, a_arg6, a_arg7);
                NoteImpact(a_this, a_ref, a_velocity, a_collidable);
                return impact;
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };

        template <std::size_t N, class V>
        void HookImpact(const V& vtable)
        {
            REL::Relocation<std::uintptr_t> vtbl{ vtable[0] };
            AddImpact<N>::func = vtbl.write_vfunc(0xBD, AddImpact<N>::thunk);
        }

        void InstallImpactHooks()
        {
            HookImpact<0>(RE::VTABLE_ArrowProjectile);
            HookImpact<1>(RE::VTABLE_MissileProjectile);
            HookImpact<2>(RE::VTABLE_FlameProjectile);
            HookImpact<3>(RE::VTABLE_ConeProjectile);
            HookImpact<4>(RE::VTABLE_BeamProjectile);
            SKSE::log::info("precision: Projectile::AddImpact hooks installed (projectile body parts need Accurate Projectile Collision)");
        }
    }

    void Init()
    {
        if (REL::Module::IsVR()) {
            SKSE::log::info("precision: not used on VR");
            return;
        }
        g_api = static_cast<PRECISION_API::IVPrecision4*>(PRECISION_API::RequestPluginAPI(PRECISION_API::InterfaceVersion::V4));
        if (!g_api) {
            SKSE::log::info("precision: Precision.dll not found (or no V4 API): body parts stay random");
            return;
        }
        const auto result = g_api->AddPreHitCallback(SKSE::GetPluginHandle(), OnPreHit);
        SKSE::log::info("precision: API V4 found, pre-hit callback {}",
            result == PRECISION_API::APIResult::OK ? "registered" : "already registered");
        InstallImpactHooks();
    }

    int TakePart(RE::Actor* victim, RE::Actor* attacker, double maxAge)
    {
        if (!g_api || !victim) {
            return -1;
        }
        std::lock_guard lock(g_lock);
        const auto it = g_stash.find(Key(victim->GetFormID(), attacker ? attacker->GetFormID() : 0));
        if (it == g_stash.end()) {
            return -1;
        }
        const Stash s = it->second;
        g_stash.erase(it);
        return Now() - s.time <= maxAge ? s.part : -1;
    }

    int TakeProjectilePart(RE::Actor* victim, RE::Actor* attacker, double maxAge, bool consume)
    {
        if (!g_api || !victim || !attacker) {
            return -1;
        }
        std::lock_guard lock(g_lock);
        const auto it = g_projStash.find(Key(victim->GetFormID(), attacker->GetFormID()));
        if (it == g_projStash.end()) {
            return -1;
        }
        const double age = GameSeconds() - it->second.time;
        if (age > maxAge || age < -1.0) {  // negative: a load or wait moved game time back
            g_projStash.erase(it);
            return -1;
        }
        const int part = it->second.part;
        if (consume) {
            g_projStash.erase(it);  // an arrow: one impact, one hit
        }
        return part;  // kept otherwise: every tick within maxAge of the last impact lands on the same part
    }

    void Reset()
    {
        std::lock_guard lock(g_lock);
        g_stash.clear();
        g_projStash.clear();
        g_capsuleLog.clear();
    }
}
