#include "Classifier.h"

#include "InjuryConfig.h"
#include "StrikeChain.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>
#include <string_view>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Classifier
{
    namespace
    {
        constexpr double kHitWindow = 0.6;  // real seconds a hit event stays usable for the damage that follows it
        constexpr double kTortureWindow = 2.0;  // real seconds a "Torture" effect stays current after it was last seen
        constexpr double kQuietRecast = 1.0;  // real seconds between QuietMarker casts on one victim (the marker lasts 3 s)
        constexpr std::uint32_t kQuietSpellId = 0x81A;  // SPEL Injury_Engine_QuietSpell
        constexpr double kCalmWindow = 3.0;  // real seconds a torture hit keeps its victim from fighting back
        constexpr double kCombatPending = 1.0;  // real seconds a combat start waits for the torture hit that caused it
        constexpr float kDrownSubmerged = 0.85f;  // submerged level (0 dry .. 1 under) at which the head is under water
        constexpr float kMinFallTime = 0.3f;  // real seconds in the air before a landing can hurt (a 300-unit drop takes ~0.9 s)
        constexpr float kGravity = 686.0f;  // Havok gravity in game units / s² (9.8 m/s² × 70 units / m)

        struct Recent
        {
            RE::FormID source = 0;  // weapon or spell
            RE::ObjectRefHandle cause;  // attacker / caster
            double when = 0.0;
            bool bash = false;  // TESHitEvent kBashAttack: a bow shove, not an arrow
        };

        struct TortureSeen
        {
            int index = -2;  // torture source index
            double when = 0.0;
        };

        // A classify-rule match. source -2 = nothing, -1 = ignore this hit (the padded whip).
        struct Match
        {
            int source = -2;
            bool unarmed = false;
        };

        std::mutex g_lock;
        std::unordered_map<RE::FormID, Recent> g_recent;  // victim -> latest hit event
        // victim -> latest "Torture" effect, from AddTarget and hit events. Damage hooks read this instead of walking
        // the active-effect list: they run inside the engine's own effect update, where a nested walk crashes.
        std::unordered_map<RE::FormID, TortureSeen> g_torture;
        struct MagicSeen
        {
            int source = -2;  // health source index (burning, freezing, shocking, ...)
            RE::FormID caster = 0;
            double when = 0.0;
        };
        // victim -> latest real health-damage spell effect, from AddTarget: a spell's damage that comes without a
        // usable hit event while the caster's hands are empty must not read as an unarmed hit (a punch).
        std::unordered_map<RE::FormID, MagicSeen> g_realMagic;
        std::unordered_map<std::uint64_t, double> g_effectLog;  // (victim << 32 | MGEF) -> last "health effect" log line
        // MagicScope: the source of the value modifier tick running on this thread (-2 none) and its caster
        thread_local int t_scopeSource = -2;
        thread_local RE::FormID t_scopeCaster = 0;
        std::unordered_map<RE::FormID, double> g_quiet;  // victim -> last QuietMarker cast
        std::unordered_map<RE::FormID, double> g_buff;  // actor -> last max-health buff change (a fortify ending)
        // Running max-health buffs (target form id << 16 | active effect unique id), recorded from the apply event so
        // their removal event can mark the actor (EffectSink).
        std::unordered_set<std::uint64_t> g_buffEffects;

        struct Pair
        {
            RE::FormID other = 0;  // torture attacker / combat target
            double when = 0.0;
        };
        std::unordered_map<RE::FormID, Pair> g_calm;  // victim -> latest torture hit (attacker)
        std::unordered_map<RE::FormID, Pair> g_combatStart;  // actor -> latest combat start (target)
        // truce pair (TruceKey: lower id, higher id) -> game days the truce ends; an actor may hold several
        std::unordered_map<std::uint64_t, double> g_truce;
        // victim -> last whip lash, for the kIgnoreFriendlyHits flags SuppressFriendHits set (own lock: the fight
        // reaction hook runs inside the engine's hit handling)
        std::mutex g_friendLock;
        std::unordered_map<RE::FormID, double> g_friendFlag;
        // Resolved once in Init (the rules do not change after kDataLoaded and their vector is not touched again):
        // classify rule -> runtime MGEF form id (ESL light masters need explicit resolution), and the ignore weapons.
        // The damage hooks compare ids; a by-name LookupForm walks the whole file list.
        std::unordered_map<const InjuryConfig::ClassifyRule*, RE::FormID> g_ruleEffect;
        std::vector<RE::FormID> g_ignoreWeapons;
        std::vector<std::pair<RE::FormID, int>> g_ruleWeapons;  // weapon_file / weapon_id rules: weapon -> source
        std::atomic<bool> g_releaseTimer{ false };  // the friend-hit release thread is running

        double NowSeconds()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        std::string_view IdOf(int index)
        {
            const auto* s = InjuryConfig::Find(index);
            return s ? std::string_view(s->id) : std::string_view(index == -1 ? "ignore" : "none");
        }

        std::optional<RE::WEAPON_TYPE> WeaponTypeOf(std::string_view name)
        {
            using Type = RE::WEAPON_TYPE;
            static const std::pair<std::string_view, Type> kTypes[] = {
                { "OneHandSword", Type::kOneHandSword },
                { "TwoHandSword", Type::kTwoHandSword },
                { "OneHandAxe", Type::kOneHandAxe },
                { "TwoHandAxe", Type::kTwoHandAxe },
                { "OneHandDagger", Type::kOneHandDagger },
                { "Bow", Type::kBow },
                { "Crossbow", Type::kCrossbow },
                { "OneHandMace", Type::kOneHandMace },
                { "Staff", Type::kStaff },
                { "HandToHandMelee", Type::kHandToHandMelee },
            };
            for (const auto& [n, t] : kTypes) {
                if (n == name) {
                    return t;
                }
            }
            return std::nullopt;
        }

        std::string_view ResistName(const RE::EffectSetting* mgef)
        {
            switch (mgef->data.resistVariable) {
            case RE::ActorValue::kResistFire:
                return "ResistFire";
            case RE::ActorValue::kResistFrost:
                return "ResistFrost";
            case RE::ActorValue::kResistShock:
                return "ResistShock";
            case RE::ActorValue::kPoisonResist:
                return "ResistPoison";
            default:
                return {};
            }
        }

        RE::TESForm* LookupForm(std::string_view file, std::uint32_t id)
        {
            if (file.empty() || id == 0) {
                return nullptr;
            }
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm(id, file) : nullptr;
        }

        RE::FormID ResolveClassifyEffectForm(std::string_view file, std::uint32_t localId)
        {
            if (file.empty() || localId == 0) {
                return 0;
            }
            const auto local = localId & 0x00FFFFFFu;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return 0;
            }
            if (auto* form = data->LookupForm(local, file)) {
                return form->GetFormID();
            }
            const RE::TESFile* mod = data->LookupLoadedLightModByName(file);
            if (!mod) {
                mod = data->LookupLoadedModByName(file);
            }
            if (!mod) {
                return 0;
            }
            if (mod->IsLight()) {
                return 0xFE000000u | (static_cast<RE::FormID>(mod->GetSmallFileCompileIndex()) << 12) | (local & 0xFFFu);
            }
            return mod->GetFormID(local);
        }

        void CacheClassifyEffectForms()
        {
            g_ruleEffect.clear();
            g_ignoreWeapons.clear();
            g_ruleWeapons.clear();
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (rule.hasWeapon) {
                    // usually another mod's weapon (DOM's slap): not installed is fine
                    if (const RE::FormID id = ResolveClassifyEffectForm(rule.weaponFile, rule.weaponId); id) {
                        g_ruleWeapons.emplace_back(id, rule.source);
                        SKSE::log::info("Classifier: weapon {} 0x{:X} -> {:08X} ({})", rule.weaponFile, rule.weaponId, id, IdOf(rule.source));
                    } else {
                        SKSE::log::info("Classifier: weapon {} 0x{:X} not loaded, rule inactive", rule.weaponFile, rule.weaponId);
                    }
                }
                if (rule.hasIgnore) {
                    if (const RE::FormID id = ResolveClassifyEffectForm(rule.ignoreFile, rule.ignoreId); id) {
                        if (std::ranges::find(g_ignoreWeapons, id) == g_ignoreWeapons.end()) {
                            g_ignoreWeapons.push_back(id);
                        }
                    } else {
                        SKSE::log::warn("injuries: classify ignore weapon {} 0x{:X} not resolved", rule.ignoreFile, rule.ignoreId);
                    }
                }
                if (!rule.hasEffect) {
                    continue;
                }
                const RE::FormID id = ResolveClassifyEffectForm(rule.effectFile, rule.effectId);
                if (!id) {
                    SKSE::log::warn("injuries: classify effect {} 0x{:X} not resolved", rule.effectFile, rule.effectId);
                    continue;
                }
                g_ruleEffect.emplace(&rule, id);
                if (const auto* conf = InjuryConfig::Find(rule.source); conf && conf->IsTorture()) {
                    SKSE::log::info("Classifier: torture MGEF {} 0x{:X} -> {:08X} ({})", rule.effectFile, rule.effectId, id,
                        conf->id);
                }
            }
        }

        bool EffectMatchesRule(const RE::EffectSetting* mgef, const InjuryConfig::ClassifyRule& rule)
        {
            if (!rule.hasEffect || !mgef) {
                return false;
            }
            const auto it = g_ruleEffect.find(&rule);
            return it != g_ruleEffect.end() && mgef->GetFormID() == it->second;
        }

        int TortureSourceOf(const RE::EffectSetting* mgef)
        {
            if (!mgef) {
                return -2;
            }
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (!rule.hasEffect) {
                    continue;
                }
                if (!EffectMatchesRule(mgef, rule)) {
                    continue;
                }
                if (const auto* conf = InjuryConfig::Find(rule.source); conf && conf->IsTorture()) {
                    return rule.source;
                }
            }
            return -2;
        }

        // An effect that takes Health as damage: a value modifier, dual value modifier or absorb on Health that is not
        // a Recover effect (those only move max health: a buff change, not a wound).
        bool DamagesHealth(const RE::EffectSetting* mgef)
        {
            using Archetype = RE::EffectArchetypes::ArchetypeID;
            if (!mgef || mgef->data.primaryAV != RE::ActorValue::kHealth || mgef->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kRecover)) {
                return false;
            }
            const auto archetype = mgef->GetArchetype();
            if (archetype == Archetype::kAbsorb) {
                return true;
            }
            return (archetype == Archetype::kValueModifier || archetype == Archetype::kDualValueModifier) && mgef->IsDetrimental();
        }

        // Health source of a real MGEF by the magic rules (effect form, absorb, effect keyword, resist), in priority
        // order; a Health damage effect no rule names is generic. -2 = not a Health damage effect, or a torture one.
        int HealthSourceOf(const RE::EffectSetting* mgef)
        {
            if (!mgef) {
                return -2;
            }
            if (TortureSourceOf(mgef) >= 0) {
                return -2;
            }
            const bool absorb = mgef->GetArchetype() == RE::EffectArchetypes::ArchetypeID::kAbsorb && mgef->data.primaryAV == RE::ActorValue::kHealth;
            const auto resist = ResistName(mgef);
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (InjuryConfig::IsTorture(rule.source)) {
                    continue;
                }
                if (rule.hasEffect) {
                    if (EffectMatchesRule(mgef, rule)) {
                        return rule.source;
                    }
                    continue;
                }
                if (rule.absorb) {
                    if (absorb) {
                        return rule.source;
                    }
                    continue;
                }
                if (!rule.effectKeywords.empty()) {
                    for (const auto& keyword : rule.effectKeywords) {
                        if (mgef->HasKeywordString(keyword.c_str())) {
                            return rule.source;
                        }
                    }
                    continue;
                }
                if (!rule.resist.empty() && !resist.empty() && rule.resist == resist) {
                    return rule.source;
                }
            }
            if (!resist.empty() || DamagesHealth(mgef)) {
                return InjuryConfig::GenericIndex();
            }
            return -2;
        }

        bool Npc(RE::Actor* actor)
        {
            return actor && actor->HasKeywordString("ActorTypeNPC");
        }

        bool UnarmedMatches(const InjuryConfig::ClassifyRule& rule, RE::Actor* attacker)
        {
            if (!rule.unarmed) {
                return false;
            }
            const bool npc = Npc(attacker);
            if (rule.npc == 1 && !npc) {
                return false;
            }
            if (rule.npc == 0 && npc) {
                return false;
            }
            if (!rule.attackerRaces.empty()) {
                const auto* race = attacker ? attacker->GetRace() : nullptr;
                const char* edid = race ? race->GetFormEditorID() : nullptr;
                if (!edid || !*edid ||
                    std::ranges::none_of(rule.attackerRaces, [&](const std::string& name) { return InjuryConfig::IEquals(name, edid); })) {
                    return false;
                }
            }
            const bool combat = attacker && attacker->IsInCombat();
            if (rule.combat == 1 && !combat) {
                return false;
            }
            // In combat a punch is always real damage (a mage out of magicka fights with fists): only the torture
            // spells and the padded whip stay torture there.
            if (rule.combat == 0 && combat) {
                return false;
            }
            return true;
        }

        Match MatchUnarmed(RE::Actor* attacker)
        {
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (UnarmedMatches(rule, attacker)) {
                    return { rule.source, true };
                }
            }
            return {};
        }

        bool WeaponTypeListed(const InjuryConfig::ClassifyRule& rule, RE::WEAPON_TYPE type)
        {
            for (const auto& name : rule.weaponTypes) {
                if (const auto parsed = WeaponTypeOf(name); parsed && *parsed == type) {
                    return true;
                }
            }
            return false;
        }

        bool IsIgnoredId(RE::FormID id)
        {
            return id && std::ranges::find(g_ignoreWeapons, id) != g_ignoreWeapons.end();
        }

        // Source of a weapon_file / weapon_id rule naming this weapon, else -2.
        int WeaponRuleSource(RE::FormID id)
        {
            for (const auto& [form, source] : g_ruleWeapons) {
                if (form == id) {
                    return source;
                }
            }
            return -2;
        }

        bool IsTortureWeaponId(RE::FormID id)
        {
            const int source = id ? WeaponRuleSource(id) : -2;
            return source >= 0 && InjuryConfig::IsTorture(source);
        }

        Match MatchWeapon(const RE::TESObjectWEAP* weapon, RE::Actor* attacker, bool bash = false)
        {
            if (IsIgnoredId(weapon->GetFormID())) {
                return { -1, false };
            }
            // a named weapon (DOM's slap -> slapping) holds in or out of combat
            if (const int source = WeaponRuleSource(weapon->GetFormID()); source >= 0) {
                return { source, false };
            }
            // A fist weapon is an unarmed hit when an unarmed rule claims this attacker. A mace stays a weapon rule.
            if (weapon->GetWeaponType() == RE::WEAPON_TYPE::kHandToHandMelee) {
                if (const Match hit = MatchUnarmed(attacker); hit.source >= 0) {
                    return hit;
                }
            }
            const auto type = weapon->GetWeaponType();
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (!WeaponTypeListed(rule, type)) {
                    continue;
                }
                // bow / crossbow: the arrow, or a bash with the bow (bludgeoning)
                if ((rule.bash == 1 && !bash) || (rule.bash == 0 && bash)) {
                    continue;
                }
                if (!rule.keyword.empty() && !weapon->HasKeywordString(rule.keyword.c_str())) {
                    continue;
                }
                if (!rule.withoutKeyword.empty() && weapon->HasKeywordString(rule.withoutKeyword.c_str())) {
                    continue;
                }
                return { rule.source, false };
            }
            return {};
        }

        // Torture "Torture" MGEF first, else the health magic rules, else -2.
        int EffectSource(const RE::EffectSetting* mgef)
        {
            if (const int torture = TortureSourceOf(mgef); torture >= 0) {
                return torture;
            }
            return HealthSourceOf(mgef);
        }

        // A spell's source: a torture effect wins; else the first effect a magic rule names; else generic when any
        // effect damages Health (an unknown damage spell must not fall to the weapon in the other hand or to fists).
        Match MatchMagic(const RE::MagicItem* item)
        {
            Match deferred{};
            const int generic = InjuryConfig::GenericIndex();
            for (const auto* effect : item->effects) {
                if (!effect || !effect->baseEffect) {
                    continue;
                }
                const auto* mgef = effect->baseEffect;
                if (const int torture = TortureSourceOf(mgef); torture >= 0) {
                    return { torture, false };
                }
                const int health = HealthSourceOf(mgef);
                if (health == -2) {
                    continue;
                }
                if (deferred.source == -2 || (deferred.source == generic && health != generic)) {
                    deferred = { health, false };
                }
            }
            return deferred;
        }

        int TortureIndexOf(const RE::EffectSetting* mgef)
        {
            return TortureSourceOf(mgef);
        }

        void NoteTortureLocked(RE::FormID victimId, int index)
        {
            if (g_torture.size() > 512) {
                g_torture.clear();
            }
            g_torture[victimId] = { index, NowSeconds() };
        }

        int ClassifyActiveTorture(RE::Actor* victim)
        {
            std::lock_guard lock(g_lock);
            const auto it = g_torture.find(victim->GetFormID());
            if (it == g_torture.end()) {
                return -2;
            }
            if (NowSeconds() - it->second.when > kTortureWindow) {
                g_torture.erase(it);
                return -2;
            }
            return it->second.index;
        }

        // Health source of a real spell effect `attacker` put on `victim` within kHitWindow, else -2.
        int RecentRealMagic(RE::Actor* victim, RE::Actor* attacker)
        {
            std::lock_guard lock(g_lock);
            const auto it = g_realMagic.find(victim->GetFormID());
            if (it == g_realMagic.end() || NowSeconds() - it->second.when > kHitWindow) {
                return -2;
            }
            return it->second.caster == attacker->GetFormID() ? it->second.source : -2;
        }

        Match ClassifyForm(RE::TESForm* form, RE::Actor* attacker, bool bash = false)
        {
            if (!form) {
                return {};
            }
            if (const auto* weapon = form->As<RE::TESObjectWEAP>()) {
                return MatchWeapon(weapon, attacker, bash);
            }
            if (const auto* magic = form->As<RE::MagicItem>()) {
                return MatchMagic(magic);
            }
            return {};
        }

        const InjuryConfig::ClassifyRule* FallingRule()
        {
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (rule.falling) {
                    return &rule;
                }
            }
            return nullptr;
        }

        // The rule's min_drop, else half of fJumpFallHeightMin (the height where vanilla fall damage starts).
        float MinDrop(const InjuryConfig::ClassifyRule& rule)
        {
            if (rule.minDrop >= 0.0f) {
                return rule.minDrop;
            }
            float height = 600.0f;
            if (auto* settings = RE::GameSettingCollection::GetSingleton()) {
                if (auto* setting = settings->GetSetting("fJumpFallHeightMin"); setting && setting->GetFloat() > 0.0f) {
                    height = setting->GetFloat();
                }
            }
            return height * 0.5f;
        }

        // A real fall only: walking down steps gives a brief fallTime with almost no drop, and fallStartHeight is
        // left over from an older fall (seen: drop -12613 while standing), so the drop must also fit the time in the
        // air (twice free fall plus 100 units of slack for jumps and gravity mods).
        int ClassifyFall(RE::Actor* victim)
        {
            const auto* rule = FallingRule();
            auto* controller = rule ? victim->GetCharController() : nullptr;
            if (!controller) {
                return -2;
            }
            const float time = controller->fallTime;
            const float drop = controller->fallStartHeight - victim->GetPositionZ();
            const float minDrop = MinDrop(*rule);
            const float maxDrop = kGravity * std::max(controller->gravity, 1.0f) * time * time + 100.0f;
            const char* reject = time <= 0.0f ? "not falling" :
                                 drop < minDrop ? "short drop" :
                                 time < kMinFallTime ? "brief fall" :
                                 drop > maxDrop ? "stale start height" :
                                                  nullptr;
            if (reject) {
                SKSE::log::debug("classify {:08X}: fallTime:{:.2f} drop:{:.0f} min_drop:{:.0f} max_drop:{:.0f} -> {}", victim->GetFormID(), time, drop,
                    minDrop, maxDrop, reject);
                return -2;
            }
            SKSE::log::info("landing {:08X}: fallTime:{:.2f} drop:{:.0f} min_drop:{:.0f} max_drop:{:.0f}", victim->GetFormID(), time, drop, minDrop,
                maxDrop);
            return rule->source;
        }

        const InjuryConfig::ClassifyRule* DrowningRule()
        {
            for (const auto& rule : InjuryConfig::ClassifyRules()) {
                if (rule.drowning) {
                    return &rule;
                }
            }
            return nullptr;
        }

        // Under water without water breathing: the head is under (kUnderwater) or the body is deep enough.
        int ClassifyDrown(RE::Actor* victim)
        {
            const auto* rule = DrowningRule();
            if (!rule) {
                return -2;
            }
            const DrownSignals s = ReadDrownSignals(victim);
            SKSE::log::debug("classify {:08X}: {}", victim->GetFormID(), s.Text());
            if (s.waterBreathing > 0.0f) {
                return -2;
            }
            return s.underwater || s.submerged >= kDrownSubmerged ? rule->source : -2;
        }

        // The padded whip (a classify rule's ignore weapon).
        bool IsIgnoredWeapon(RE::FormID source)
        {
            return IsIgnoredId(source);
        }

        // Ends the combat a torture hit started: the victim (and its alarm on the player) stands down. SKSE task,
        // because combat and hit events arrive inside the engine's own update.
        // Main thread. The actor (and its alarm on the player) stands down.
        // `clearAnger` (truces only): the actor is no longer angry with the player either, else it may fight again.
        bool StopCombatNow(RE::FormID actorId, bool clearAnger = false)
        {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
            if (!actor || actor->IsDead()) {
                return false;
            }
            actor->StopCombat();
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                lists->StopCombatAndAlarmOnActor(actor, false);
            }
            if (clearAnger && actor->IsAngryWithPlayer()) {
                actor->GetActorRuntimeData().boolFlags.reset(RE::Actor::BOOL_FLAGS::kAngryWithPlayer);
                SKSE::log::info("truce: {:08X} no longer angry with the player", actorId);
            }
            return true;
        }

        void StopCombatLater(RE::FormID victimId, RE::FormID attackerId)
        {
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([victimId, attackerId]() {
                // ForgetCalm (Start_Fighting) may have run since this was queued: then the new fight stays.
                {
                    std::lock_guard lock(g_lock);
                    const auto it = g_calm.find(victimId);
                    if (it == g_calm.end() || it->second.other != attackerId) {
                        SKSE::log::debug("calm: stop of {:08X} against {:08X} dropped (calm forgotten)", victimId, attackerId);
                        return;
                    }
                }
                if (StopCombatNow(victimId)) {
                    SKSE::log::debug("calm: victim {:08X} stops fighting torture attacker {:08X}", victimId, attackerId);
                }
            });
        }

        double GameDays()
        {
            const auto* calendar = RE::Calendar::GetSingleton();
            return calendar ? calendar->GetCurrentGameTime() : 0.0;
        }

        std::uint64_t TruceKey(RE::FormID a, RE::FormID b)
        {
            const auto [lo, hi] = std::minmax(a, b);
            return (static_cast<std::uint64_t>(lo) << 32) | hi;
        }

        // Caller holds g_lock. True while `actorId` has an unexpired truce with `otherId` (0: with anyone).
        bool InTruceLocked(RE::FormID actorId, RE::FormID otherId)
        {
            const double today = GameDays();
            std::erase_if(g_truce, [today](const auto& entry) { return today > entry.second; });
            if (otherId != 0) {
                return g_truce.contains(TruceKey(actorId, otherId));
            }
            return std::ranges::any_of(g_truce, [actorId](const auto& entry) {
                return static_cast<RE::FormID>(entry.first >> 32) == actorId || static_cast<RE::FormID>(entry.first) == actorId;
            });
        }

        // Caller holds g_lock. A combat start that came before this hit (same attacker) is ended now.
        void NoteCalmLocked(RE::FormID victimId, RE::FormID attackerId, double now)
        {
            if (g_calm.size() > 512) {
                g_calm.clear();
            }
            g_calm[victimId] = { attackerId, now };
            if (const auto it = g_combatStart.find(victimId);
                it != g_combatStart.end() && it->second.other == attackerId && now - it->second.when <= kCombatPending) {
                g_combatStart.erase(it);
                StopCombatLater(victimId, attackerId);
            }
        }

        class CombatSink : public RE::BSTEventSink<RE::TESCombatEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* event, RE::BSTEventSource<RE::TESCombatEvent>*) override
            {
                if (!event || !event->actor || !event->targetActor || *event->newState != RE::ACTOR_COMBAT_STATE::kCombat) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const RE::FormID actorId = event->actor->GetFormID();
                const RE::FormID targetId = event->targetActor->GetFormID();
                const double now = NowSeconds();
                std::lock_guard lock(g_lock);
                if (InTruceLocked(actorId, targetId)) {
                    SKSE::log::info("truce: {:08X} kept from fighting {:08X}", actorId, targetId);
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([actorId, targetId]() {
                            {
                                // ForgetTruces / ForgetCalm (Start_Fighting) may have run since this was queued
                                std::lock_guard lock(g_lock);
                                if (!InTruceLocked(actorId, targetId)) {
                                    SKSE::log::info("truce: stop of {:08X} against {:08X} dropped (truce forgotten)", actorId, targetId);
                                    return;
                                }
                            }
                            StopCombatNow(actorId, true);
                        });
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (const auto it = g_calm.find(actorId); it != g_calm.end() && it->second.other == targetId && now - it->second.when <= kCalmWindow) {
                    StopCombatLater(actorId, targetId);
                    return RE::BSEventNotifyControl::kContinue;
                }
                // The torture hit may be reported after the combat start: keep it for NoteCalmLocked.
                if (g_combatStart.size() > 512) {
                    g_combatStart.clear();
                }
                g_combatStart[actorId] = { targetId, now };
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* event, RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                if (event && event->target) {
                    int torture = -2;
                    if (const auto* item = event->source ? RE::TESForm::LookupByID<RE::MagicItem>(event->source) : nullptr) {
                        for (const auto* effect : item->effects) {
                            if (effect && (torture = TortureIndexOf(effect->baseEffect)) >= 0) {
                                break;
                            }
                        }
                    }
                    const bool whip = torture < 0 && IsIgnoredWeapon(event->source);
                    // a torture weapon (DOM's slap): calm only, the spell-tick cache below stays spells only
                    const bool tortureWeapon = torture < 0 && IsTortureWeaponId(event->source);
                    // Only the bash flag: an arrow that hits an actor reports no projectile in its hit event either.
                    const bool bash = event->flags.any(RE::TESHitEvent::Flag::kBashAttack);
                    SKSE::log::debug("hit event target:{:08X} source:{:08X} cause:{:08X} projectile:{:08X} bash:{} torture:{} whip:{} torture weapon:{}",
                        event->target->GetFormID(), event->source, event->cause ? event->cause->GetFormID() : 0, event->projectile, bash,
                        IdOf(torture), whip, tortureWeapon);
                    // a running torture's melee swing connected (spells and projectiles do not count)
                    if (event->cause && torture < 0 && !event->projectile &&
                        !(event->source && RE::TESForm::LookupByID<RE::MagicItem>(event->source))) {
                        StrikeChain::NoteMeleeHit(event->cause->GetFormID(), event->target->GetFormID());
                    }
                    std::lock_guard lock(g_lock);
                    if ((torture >= 0 || whip || tortureWeapon) && event->cause && event->target->Is(RE::FormType::ActorCharacter)) {
                        NoteCalmLocked(event->target->GetFormID(), event->cause->GetFormID(), NowSeconds());
                    }
                    if (g_recent.size() > 512) {
                        g_recent.clear();
                    }
                    g_recent[event->target->GetFormID()] = { event->source, event->cause ? event->cause->GetHandle() : RE::ObjectRefHandle{},
                        NowSeconds(), bash };
                    if (torture >= 0) {
                        NoteTortureLocked(event->target->GetFormID(), torture);
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // A buff that raises max health (Fortify Health, Courage): its end lowers health without a wound.
        bool IsMaxHealthBuff(const RE::ActiveEffect* ae)
        {
            using Archetype = RE::EffectSetting::Archetype;
            const auto* mgef = ae && ae->effect ? ae->effect->baseEffect : nullptr;
            if (!mgef || mgef->data.primaryAV != RE::ActorValue::kHealth || mgef->IsDetrimental() || ae->magnitude <= 0.0f) {
                return false;
            }
            const auto archetype = mgef->GetArchetype();
            if (archetype == Archetype::kPeakValueModifier) {
                return true;
            }
            return (archetype == Archetype::kValueModifier || archetype == Archetype::kDualValueModifier) &&
                   mgef->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kRecover);
        }

        std::uint64_t BuffKey(RE::FormID target, std::uint16_t uniqueId)
        {
            return (static_cast<std::uint64_t>(target) << 16) | uniqueId;
        }

        // Fortify Health ending on an actor already missing health reaches only an attacker-less HandleHealthDamage,
        // which the damage-modifier shrink test cannot tell from damage (KNOWLEDGEBASE). The effect's removal event
        // marks the actor instead. The apply event records the buff from an SKSE task: the event can come from inside
        // the engine's effect update, where walking the effect list crashes; the removal only reads the record.
        class EffectSink : public RE::BSTEventSink<RE::TESActiveEffectApplyRemoveEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESActiveEffectApplyRemoveEvent* event,
                RE::BSTEventSource<RE::TESActiveEffectApplyRemoveEvent>*) override
            {
                auto* target = event && event->target ? event->target->As<RE::Actor>() : nullptr;
                if (!target) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const RE::FormID targetId = target->GetFormID();
                const std::uint16_t uniqueId = event->activeEffectUniqueID;
                if (!event->isApplied) {
                    bool buff = false;
                    {
                        std::lock_guard lock(g_lock);
                        buff = g_buffEffects.erase(BuffKey(targetId, uniqueId)) > 0;
                    }
                    if (buff) {
                        NoteBuffChange(target);
                        SKSE::log::info("[buff] effect {} ended on {:08X}: max health buff, its health loss is no wound", uniqueId, targetId);
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([targetId, uniqueId]() {
                        auto* actor = RE::TESForm::LookupByID<RE::Actor>(targetId);
                        auto* magic = actor ? actor->AsMagicTarget() : nullptr;
                        if (!magic) {
                            return;
                        }
                        // VisitEffects, not GetActiveEffectList / VisitActiveEffects (VR snapshot, SE-only id on AE)
                        struct Visitor : RE::MagicTarget::ForEachActiveEffectVisitor
                        {
                            std::uint16_t id;
                            bool buff = false;
                            explicit Visitor(std::uint16_t a_id) : id(a_id) {}
                            RE::BSContainer::ForEachResult Accept(RE::ActiveEffect* ae) override
                            {
                                if (!ae || ae->usUniqueID != id) {
                                    return RE::BSContainer::ForEachResult::kContinue;
                                }
                                buff = !ae->flags.any(RE::ActiveEffect::Flag::kDispelled) && IsMaxHealthBuff(ae);
                                return RE::BSContainer::ForEachResult::kStop;
                            }
                        };
                        Visitor visitor(uniqueId);
                        magic->VisitEffects(visitor);
                        if (!visitor.buff) {
                            return;
                        }
                        std::lock_guard lock(g_lock);
                        if (g_buffEffects.size() > 1024) {
                            g_buffEffects.clear();
                        }
                        g_buffEffects.insert(BuffKey(targetId, uniqueId));
                        SKSE::log::debug("[buff] effect {} on {:08X}: max health buff recorded", uniqueId, targetId);
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Init()
    {
        CacheClassifyEffectForms();
        for (const auto& rule : InjuryConfig::ClassifyRules()) {
            for (const auto& name : rule.weaponTypes) {
                if (!WeaponTypeOf(name)) {
                    SKSE::log::warn("injuries: {} classify weapon_types: unknown \"{}\"", IdOf(rule.source), name);
                }
            }
        }
        static HitSink sink;
        static CombatSink combatSink;
        static EffectSink effectSink;
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESHitEvent>(&sink);
            holder->AddEventSink<RE::TESCombatEvent>(&combatSink);
            holder->AddEventSink<RE::TESActiveEffectApplyRemoveEvent>(&effectSink);
            SKSE::log::info("Classifier: hit, combat and active effect event sinks registered");
        }
    }

    void NoteCalm(RE::Actor* victim, RE::Actor* attacker)
    {
        if (!victim || !attacker) {
            return;
        }
        std::lock_guard lock(g_lock);
        NoteCalmLocked(victim->GetFormID(), attacker->GetFormID(), NowSeconds());
    }

    bool IsWhipAttacker(RE::Actor* attacker)
    {
        if (!attacker) {
            return false;
        }
        for (const bool left : { false, true }) {
            if (const auto* equipped = attacker->GetEquippedObject(left); equipped && IsIgnoredWeapon(equipped->GetFormID())) {
                return true;
            }
        }
        return false;
    }

    bool IsTortureAttacker(RE::Actor* attacker)
    {
        if (!attacker) {
            return false;
        }
        // The fight-reaction hook does not know which hand struck: a real weapon in either hand (anything but the
        // padded whip or a torture weapon; spells and shields don't count) makes the hit a possible real attack, and
        // the torture calm (CombatSink) still covers a whip lash from such an attacker.
        for (const bool left : { false, true }) {
            const auto* equipped = attacker->GetEquippedObject(left);
            if (equipped && equipped->IsWeapon() && !IsIgnoredWeapon(equipped->GetFormID()) && !IsTortureWeaponId(equipped->GetFormID())) {
                return false;
            }
        }
        if (IsWhipAttacker(attacker)) {
            return true;
        }
        // a torture weapon (DOM's slap) in either hand
        for (const bool left : { false, true }) {
            if (const auto* equipped = attacker->GetEquippedObject(left); equipped && IsTortureWeaponId(equipped->GetFormID())) {
                return true;
            }
        }
        if (attacker->GetEquippedObject(false) || attacker->GetEquippedObject(true)) {
            return false;
        }
        // out-of-combat fists (punching): the same unarmed rule Classify uses
        const Match hit = MatchUnarmed(attacker);
        const auto* conf = hit.source >= 0 ? InjuryConfig::Find(hit.source) : nullptr;
        return conf && conf->IsTorture();
    }

    // The timed release normally comes from TakeHits (the Papyrus sync loop). A reaction that never made a wound (the
    // lash did not apply, the hit was blocked) may never start that loop, so a background timer releases as well.
    void ScheduleFriendRelease()
    {
        if (g_releaseTimer.exchange(true)) {
            return;
        }
        std::thread([]() {
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
                {
                    std::lock_guard lock(g_friendLock);
                    if (g_friendFlag.empty()) {
                        g_releaseTimer.store(false);  // under the lock: a flag set after this starts a new timer
                        return;
                    }
                }
                ReleaseFriendHits(false);
            }
        }).detach();
    }

    void SuppressFriendHits(RE::Actor* victim)
    {
        if (!victim) {
            return;
        }
        constexpr auto kFlag = static_cast<std::uint32_t>(RE::TESObjectREFR::RecordFlags::kIgnoreFriendlyHits);
        std::lock_guard lock(g_friendLock);
        const RE::FormID victimId = victim->GetFormID();
        if (const auto it = g_friendFlag.find(victimId); it != g_friendFlag.end()) {
            it->second = NowSeconds();
            victim->formFlags |= kFlag;
            return;
        }
        if (victim->formFlags & kFlag) {
            return;  // set by the game or another mod: not ours to clear
        }
        victim->formFlags |= kFlag;
        g_friendFlag[victimId] = NowSeconds();
        SKSE::log::debug("calm: victim {:08X} ignores friendly hits while whipped", victimId);
        ScheduleFriendRelease();  // only starts a thread; it takes g_friendLock itself after a second
    }

    void ReleaseFriendHits(bool all)
    {
        const auto release = [](bool everything) {
            constexpr auto kFlag = static_cast<std::uint32_t>(RE::TESObjectREFR::RecordFlags::kIgnoreFriendlyHits);
            std::lock_guard lock(g_friendLock);
            const double now = NowSeconds();
            for (auto it = g_friendFlag.begin(); it != g_friendFlag.end();) {
                if (!everything && now - it->second <= kCalmWindow) {
                    ++it;
                    continue;
                }
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(it->first)) {
                    actor->formFlags &= ~kFlag;
                }
                SKSE::log::debug("calm: victim {:08X} counts friendly hits again", it->first);
                it = g_friendFlag.erase(it);
            }
        };
        if (all) {
            release(true);
            return;
        }
        {
            std::lock_guard lock(g_friendLock);
            if (g_friendFlag.empty()) {
                return;
            }
        }
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([release]() { release(false); });
        }
    }

    void ForgetCalm(RE::Actor* a, RE::Actor* b)
    {
        if (!a || !b) {
            return;
        }
        const RE::FormID aId = a->GetFormID();
        const RE::FormID bId = b->GetFormID();
        {
            std::lock_guard lock(g_lock);
            const auto erase = [](std::unordered_map<RE::FormID, Pair>& map, RE::FormID key, RE::FormID other) {
                if (const auto it = map.find(key); it != map.end() && it->second.other == other) {
                    map.erase(it);
                }
            };
            erase(g_calm, aId, bId);
            erase(g_calm, bId, aId);
            erase(g_combatStart, aId, bId);
            erase(g_combatStart, bId, aId);
            g_truce.erase(TruceKey(aId, bId));
        }
        constexpr auto kFlag = static_cast<std::uint32_t>(RE::TESObjectREFR::RecordFlags::kIgnoreFriendlyHits);
        std::lock_guard lock(g_friendLock);
        for (auto* actor : { a, b }) {
            if (const auto it = g_friendFlag.find(actor->GetFormID()); it != g_friendFlag.end()) {
                actor->formFlags &= ~kFlag;
                g_friendFlag.erase(it);
            }
        }
        SKSE::log::debug("calm: forgotten between {:08X} and {:08X}", aId, bId);
    }

    void StopFighting(RE::Actor* actor)
    {
        auto* tasks = actor ? SKSE::GetTaskInterface() : nullptr;
        if (!tasks) {
            return;
        }
        tasks->AddTask([id = actor->GetFormID()]() {
            if (StopCombatNow(id, true)) {
                SKSE::log::info("truce: {:08X} stops fighting", id);
            }
        });
    }

    void NoteTruce(RE::Actor* a, RE::Actor* b, float untilGameDays)
    {
        if (!a || !b || a == b) {
            return;
        }
        const RE::FormID aId = a->GetFormID();
        const RE::FormID bId = b->GetFormID();
        {
            std::lock_guard lock(g_lock);
            const double today = GameDays();
            std::erase_if(g_truce, [today](const auto& entry) { return today > entry.second; });
            g_truce[TruceKey(aId, bId)] = untilGameDays;
        }
        SKSE::log::info("truce: {:08X} and {:08X} until game day {:.2f}", aId, bId, untilGameDays);
    }

    void ResetTruces()
    {
        std::lock_guard lock(g_lock);
        g_truce.clear();
    }

    void ResetSession()
    {
        {
            std::lock_guard lock(g_lock);
            g_truce.clear();
            g_recent.clear();
            g_torture.clear();
            g_realMagic.clear();
            g_quiet.clear();
            g_buff.clear();
            g_buffEffects.clear();
            g_calm.clear();
            g_combatStart.clear();
        }
        ReleaseFriendHits(true);
    }

    void ForgetTruces(RE::Actor* actor)
    {
        if (!actor) {
            return;
        }
        const RE::FormID id = actor->GetFormID();
        std::size_t dropped = 0;
        {
            std::lock_guard lock(g_lock);
            dropped = std::erase_if(g_truce, [id](const auto& entry) {
                return static_cast<RE::FormID>(entry.first >> 32) == id || static_cast<RE::FormID>(entry.first) == id;
            });
        }
        if (dropped > 0) {
            SKSE::log::info("truce: {:08X} drops {} truce(s)", id, dropped);
        }
    }

    void OnStoodUp(RE::Actor* actor)
    {
        if (!actor) {
            return;
        }
        {
            std::lock_guard lock(g_lock);
            if (!InTruceLocked(actor->GetFormID(), 0)) {
                return;
            }
        }
        SKSE::log::info("truce: {:08X} stood up, standing down again", actor->GetFormID());
        StopFighting(actor);
    }

    void NoteEffect(RE::Actor* victim, RE::Effect* effect, RE::TESObjectREFR* caster)
    {
        if (!victim || !effect) {
            return;
        }
        // only an effect that touches Health is real health-damage magic (a resist-tagged Stamina / Magicka drain is not)
        const auto* base = effect->baseEffect;
        const bool touchesHealth = base && (base->data.primaryAV == RE::ActorValue::kHealth || base->data.secondaryAV == RE::ActorValue::kHealth);
        if (const int health = touchesHealth ? HealthSourceOf(base) : -1; health >= 0 && caster) {
            bool describe = false;
            {
                std::lock_guard lock(g_lock);
                if (g_realMagic.size() > 512) {
                    g_realMagic.clear();
                }
                const double now = NowSeconds();
                g_realMagic[victim->GetFormID()] = { health, caster->GetFormID(), now };
                // one line per victim and effect every 10 s: the MGEF facts the magic rules can match on
                if (g_effectLog.size() > 512) {
                    g_effectLog.clear();
                }
                double& last = g_effectLog[(static_cast<std::uint64_t>(victim->GetFormID()) << 32) | base->GetFormID()];
                if (now - last >= 10.0) {
                    last = now;
                    describe = true;
                }
            }
            if (describe) {
                std::string keywords;
                for (std::uint32_t i = 0; i < base->numKeywords; ++i) {
                    const auto* keyword = base->keywords ? base->keywords[i] : nullptr;
                    const char* edid = keyword ? keyword->GetFormEditorID() : nullptr;
                    if (edid && *edid) {
                        keywords += keywords.empty() ? edid : std::string(",") + edid;
                    }
                }
                const auto resist = ResistName(base);
                SKSE::log::info("health effect: victim {:08X} caster {:08X} effect {:08X} archetype:{} resist:{} detrimental:{} hostile:{} keywords:[{}] -> {}",
                    victim->GetFormID(), caster->GetFormID(), base->GetFormID(), static_cast<int>(base->GetArchetype()),
                    resist.empty() ? std::string_view("none") : resist, base->IsDetrimental(), base->IsHostile(), keywords, IdOf(health));
            }
        }
        if (const int index = TortureIndexOf(effect->baseEffect); index >= 0) {
            std::lock_guard lock(g_lock);
            const RE::FormID victimId = victim->GetFormID();
            const auto it = g_torture.find(victimId);
            const bool announce = it == g_torture.end() || NowSeconds() - it->second.when > kTortureWindow || it->second.index != index;
            NoteTortureLocked(victimId, index);
            if (announce) {
                SKSE::log::info("torture effect: victim {:08X} source {}", victimId, IdOf(index));
            }
        }
    }

    int HealthSourceOfEffect(const RE::EffectSetting* mgef)
    {
        return HealthSourceOf(mgef);
    }

    MagicScope::MagicScope(int source, RE::FormID caster) : previousSource(t_scopeSource), previousCaster(t_scopeCaster)
    {
        t_scopeSource = source;
        t_scopeCaster = caster;
    }

    MagicScope::~MagicScope()
    {
        t_scopeSource = previousSource;
        t_scopeCaster = previousCaster;
    }

    int TortureSourceOfEffect(const RE::EffectSetting* mgef)
    {
        const int source = TortureSourceOf(mgef);
        return source >= 0 ? source : -1;
    }

    int TortureSourceOfSpell(const RE::MagicItem* item)
    {
        if (!item) {
            return -1;
        }
        for (const auto* effect : item->effects) {
            if (const int source = effect ? TortureSourceOf(effect->baseEffect) : -2; source >= 0) {
                return source;
            }
        }
        return -1;
    }

    int Classify(RE::Actor* victim, RE::Actor* attacker, bool* physicalMelee, bool* unarmedForm, bool* uncaused)
    {
        if (uncaused) {
            *uncaused = false;
        }
        if (!victim) {
            return -1;
        }
        const auto setPhysical = [&](bool value) {
            if (physicalMelee) {
                *physicalMelee = value;
            }
        };
        if (unarmedForm) {
            *unarmedForm = false;
        }
        const auto take = [&](const Match& hit, bool physical) {
            setPhysical(physical);
            if (unarmedForm) {
                *unarmedForm = hit.unarmed;
            }
            return hit.source;
        };
        // a value modifier tick on this thread (drain, poison, a burning spell): its own effect names the damage
        if (t_scopeSource >= 0 && (!attacker || !t_scopeCaster || attacker->GetFormID() == t_scopeCaster)) {
            SKSE::log::debug("classify {:08X}: effect tick by {:08X} -> {}", victim->GetFormID(), t_scopeCaster, IdOf(t_scopeSource));
            return take({ t_scopeSource, false }, false);
        }
        RE::FormID sourceId = 0;
        RE::ObjectRefHandle cause;
        bool bash = false;
        {
            std::lock_guard lock(g_lock);
            if (const auto it = g_recent.find(victim->GetFormID()); it != g_recent.end() && NowSeconds() - it->second.when <= kHitWindow) {
                sourceId = it->second.source;
                cause = it->second.cause;
                bash = it->second.bash;
            }
        }
        const RE::FormID victimId = victim->GetFormID();
        // A recent Torture Padded Whip hit event is not the answer for every damage call in its window: a spell from the other
        // hand or a drowning tick right after must still be classified. Only the hands loop below (this call's own
        // attacker holds the whip) or the last fallback returns ignore for it.
        bool whipEvent = false;
        if (sourceId) {
            // Another attacker's event (A's Torture Flames tick while B's sword hit arrives before its own event) does
            // not name this damage: B's hit would turn into torture and be given back in full.
            if (auto causeRef = cause.get(); attacker && causeRef) {
                if (auto* causeActor = causeRef->As<RE::Actor>(); causeActor && causeActor != attacker) {
                    SKSE::log::debug("classify {:08X}: hit event form {:08X} from {:08X}, not attacker {:08X}: event from another attacker, ignored",
                        victimId, sourceId, causeActor->GetFormID(), attacker->GetFormID());
                    sourceId = 0;
                }
            }
        }
        if (sourceId) {
            auto causeRef = cause.get();
            auto* hitter = attacker ? attacker : causeRef ? causeRef->As<RE::Actor>() : nullptr;
            auto* form = RE::TESForm::LookupByID(sourceId);
            const Match hit = ClassifyForm(form, hitter, bash);
            if (hit.source == -1) {
                whipEvent = true;
                sourceId = 0;
            } else if (hit.source != -2) {
                SKSE::log::debug("classify {:08X}: hit event form {:08X}{} -> {}", victimId, sourceId, bash ? " (bash)" : "", IdOf(hit.source));
                return take(hit, form && form->IsWeapon());
            }
            if (const int active = ClassifyActiveTorture(victim); active != -2) {
                SKSE::log::debug("classify {:08X}: hit form {:08X} unknown, torture effect -> {}", victimId, sourceId, IdOf(active));
                return take({ active, false }, false);
            }
        }
        if (attacker) {
            // Both hands first: a Torture Padded Whip in one hand must not swallow the beam of a "Torture" spell in the
            // other (the whip's ignore result lets the game apply the spell damage untouched, so torture could kill).
            RE::TESForm* hands[2] = { attacker->GetEquippedObject(false), attacker->GetEquippedObject(true) };
            Match matches[2] = { ClassifyForm(hands[0], attacker), ClassifyForm(hands[1], attacker) };
            const int active = ClassifyActiveTorture(victim);
            int pick = -1;
            for (int i = 0; i < 2 && pick < 0; ++i) {
                // the victim burns from this hand's torture spell right now: a beam tick
                if (active >= 0 && matches[i].source == active && hands[i] && !hands[i]->IsWeapon()) {
                    pick = i;
                }
            }
            for (int i = 0; i < 2 && pick < 0; ++i) {
                if (matches[i].source >= 0) {
                    pick = i;
                }
            }
            if (pick >= 0) {
                SKSE::log::debug("classify {:08X}: attacker {:08X} equipped {:08X} -> {}", victimId, attacker->GetFormID(),
                    hands[pick]->GetFormID(), IdOf(matches[pick].source));
                // an equipped spell (Torture Sparks, ...) ticks every frame: only a weapon is a melee hit
                return take(matches[pick], hands[pick]->IsWeapon());
            }
            if (matches[0].source == -1 || matches[1].source == -1) {
                if (active != -2) {
                    SKSE::log::debug("classify {:08X}: attacker {:08X} holds the padded whip but torture effect -> {}", victimId,
                        attacker->GetFormID(), IdOf(active));
                    return take({ active, false }, false);
                }
                SKSE::log::debug("classify {:08X}: attacker {:08X} padded whip -> ignore", victimId, attacker->GetFormID());
                return take({ -1, false }, true);
            }
            if (!hands[0] && !hands[1]) {
                if (active != -2) {
                    SKSE::log::debug("classify {:08X}: attacker {:08X} unarmed but torture effect -> {}", victimId, attacker->GetFormID(),
                        IdOf(active));
                    return take({ active, false }, false);
                }
                if (const int spell = RecentRealMagic(victim, attacker); spell >= 0) {
                    SKSE::log::debug("classify {:08X}: attacker {:08X} unarmed but spell effect -> {}", victimId, attacker->GetFormID(),
                        IdOf(spell));
                    return take({ spell, false }, false);
                }
                const Match hit = MatchUnarmed(attacker);
                SKSE::log::debug("classify {:08X}: attacker {:08X} unarmed {} -> {}", victimId, attacker->GetFormID(),
                    Npc(attacker) ? "npc" : "creature", IdOf(hit.source >= 0 ? hit.source : InjuryConfig::GenericIndex()));
                if (hit.source >= 0) {
                    return take(hit, true);
                }
                return take({ InjuryConfig::GenericIndex(), false }, true);
            }
        }
        if (const int active = ClassifyActiveTorture(victim); active != -2) {
            SKSE::log::debug("classify {:08X}: torture spell effect active -> {}", victimId, IdOf(active));
            return take({ active, false }, false);
        }
        if (!sourceId && !attacker) {
            // drowning first: a drowning actor may also be falling through the water
            if (const int drown = ClassifyDrown(victim); drown != -2) {
                SKSE::log::debug("classify {:08X}: drowning -> {}", victimId, IdOf(drown));
                return take({ drown, false }, false);
            }
            if (const int fall = ClassifyFall(victim); fall != -2) {
                SKSE::log::debug("classify {:08X}: landing -> {}", victimId, IdOf(fall));
                return take({ fall, false }, false);
            }
        }
        if (whipEvent) {
            SKSE::log::debug("classify {:08X}: padded whip hit event, nothing else -> ignore", victimId);
            return take({ -1, false }, true);
        }
        SKSE::log::debug("classify {:08X}: no hit event or attacker weapon (hit form {:08X}) -> generic", victimId, sourceId);
        if (uncaused && !sourceId && !attacker) {
            *uncaused = true;  // scripted damage (another mod), held until it sticks
        }
        return take({ InjuryConfig::GenericIndex(), false }, false);
    }

    int ClassifyMelee(RE::Actor* victim, RE::Actor* attacker, const RE::TESObjectWEAP* weapon, bool bash, bool* unarmedForm)
    {
        if (unarmedForm) {
            *unarmedForm = false;
        }
        if (!victim) {
            return -2;
        }
        // The hit's own weapon: the whip -> -1, fists -> the unarmed rule, any other weapon -> its weapon rule. A live
        // spell effect or an older hit event never replaces it.
        // arrows pass through this handler too: a bow or crossbow is a bash only when the HitData says so
        const Match hit = weapon ? MatchWeapon(weapon, attacker, bash) : MatchUnarmed(attacker);
        if (unarmedForm) {
            *unarmedForm = hit.unarmed;
        }
        SKSE::log::debug("classify {:08X}: melee hit weapon {:08X} attacker {:08X}{} -> {}", victim->GetFormID(), weapon ? weapon->GetFormID() : 0,
            attacker ? attacker->GetFormID() : 0, bash ? " (bash)" : "", IdOf(hit.source));
        return hit.source;
    }

    std::string DrownSignals::Text() const
    {
        return std::format("underwater:{} inWater:{} swimming:{} underWaterTimer:{:.1f} submerged:{:.2f} waterBreathing:{:.0f}", underwater,
            inWater, swimming, timer, submerged, waterBreathing);
    }

    DrownSignals ReadDrownSignals(RE::Actor* actor)
    {
        DrownSignals s;
        if (!actor) {
            return s;
        }
        const auto& data = actor->GetActorRuntimeData();
        s.underwater = data.boolFlags.all(RE::Actor::BOOL_FLAGS::kUnderwater);
        s.inWater = data.boolBits.all(RE::Actor::BOOL_BITS::kInWater);
        s.swimming = data.boolBits.all(RE::Actor::BOOL_BITS::kSwimming);
        s.timer = data.underWaterTimer;
        if (auto* cell = actor->GetParentCell()) {
            s.submerged = actor->GetSubmergedLevel(actor->GetPositionZ(), cell);
        }
        s.waterBreathing = actor->AsActorValueOwner()->GetActorValue(RE::ActorValue::kWaterBreathing);
        return s;
    }

    void MarkQuiet(RE::Actor* victim)
    {
        auto* tasks = SKSE::GetTaskInterface();
        if (!victim || !tasks) {
            return;
        }
        {
            std::lock_guard lock(g_lock);
            const double now = NowSeconds();
            if (g_quiet.size() > 512) {
                g_quiet.clear();
            }
            double& last = g_quiet[victim->GetFormID()];
            if (now - last < kQuietRecast) {
                return;
            }
            last = now;
        }
        tasks->AddTask([handle = victim->GetHandle()]() {
            static auto* spell = skyrim_cast<RE::SpellItem*>(LookupForm("Injury_Engine.esp", kQuietSpellId));
            auto ref = handle.get();
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            auto* caster = actor && !actor->IsDead() ? actor->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant) : nullptr;
            if (!spell || !caster) {
                return;
            }
            caster->CastSpellImmediate(spell, true, actor, 1.0f, false, 0.0f, nullptr);
            SKSE::log::debug("quiet marker: victim {:08X}", actor->GetFormID());
        });
    }

    void NoteBuffChange(RE::Actor* actor)
    {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_lock);
        if (g_buff.size() > 512) {
            g_buff.clear();
        }
        g_buff[actor->GetFormID()] = NowSeconds();
    }

    bool RecentBuffChange(RE::Actor* actor, double seconds)
    {
        if (!actor) {
            return false;
        }
        std::lock_guard lock(g_lock);
        const auto it = g_buff.find(actor->GetFormID());
        return it != g_buff.end() && NowSeconds() - it->second <= seconds;
    }
}
