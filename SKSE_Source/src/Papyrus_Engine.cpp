#include "Classifier.h"
#include "InjuryConfig.h"
#include "InjuryEngine.h"
#include "Overlay.h"
#include "StrikeChain.h"
#include "TruceDecision.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

// Natives for Scripts/Source/Injury_Engine_Engine.psc
namespace
{
    std::int32_t Hit(RE::StaticFunctionTag*, RE::Actor* actor, RE::Actor* attacker, RE::BSFixedString sourceId)
    {
        const auto result = InjuryEngine::Hit(actor, attacker, sourceId.c_str());
        Overlay::Notify();
        return result;
    }

    std::int32_t HitPart(RE::StaticFunctionTag*, RE::Actor* actor, RE::Actor* attacker, RE::BSFixedString sourceId, std::int32_t part)
    {
        const auto result = InjuryEngine::HitPart(actor, attacker, sourceId.c_str(), part);
        Overlay::Notify();
        return result;
    }

    std::int32_t RealHit(RE::StaticFunctionTag*, RE::Actor* actor, RE::Actor* attacker, RE::BSFixedString sourceId, std::int32_t points)
    {
        const auto result = InjuryEngine::RealHit(actor, attacker, sourceId.c_str(), points);
        Overlay::Notify();
        return result;
    }

    // RealHit without narration (External_Damage narrate False): the wound lands, no hit is queued.
    std::int32_t RealHitQuiet(RE::StaticFunctionTag*, RE::Actor* actor, RE::Actor* attacker, RE::BSFixedString sourceId, std::int32_t points)
    {
        const auto result = InjuryEngine::RealHit(actor, attacker, sourceId.c_str(), points, false);
        Overlay::Notify();
        return result;
    }

    bool HasHealth(RE::StaticFunctionTag*, RE::BSFixedString sourceId)
    {
        return InjuryConfig::IndexOf(sourceId.c_str(), false) >= 0;
    }

    std::int32_t HealPart(RE::StaticFunctionTag*, RE::Actor* actor, std::int32_t part, float health)
    {
        const auto result = InjuryEngine::HealPart(actor, part, health);
        Overlay::Notify();
        return result;
    }

    std::int32_t PartIndex(RE::StaticFunctionTag*, RE::BSFixedString name)
    {
        return InjuryEngine::PartIndex(name.c_str());
    }

    bool HasOpenWounds(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::HasOpenWounds(actor);
    }

    bool IsHealing(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::IsHealing(actor);
    }

    std::vector<std::int32_t> TakeHits(RE::StaticFunctionTag*)
    {
        auto result = InjuryEngine::TakeHits();
        Overlay::Notify();
        Classifier::ReleaseFriendHits(false);  // whip victims count friendly hits again after the lashes stop
        return result;
    }

    std::vector<RE::Actor*> HitVictims(RE::StaticFunctionTag*)
    {
        return InjuryEngine::HitVictims();
    }

    std::vector<RE::Actor*> HitAttackers(RE::StaticFunctionTag*)
    {
        return InjuryEngine::HitAttackers();
    }

    std::vector<RE::BSFixedString> TakeDeaths(RE::StaticFunctionTag*)
    {
        std::vector<RE::BSFixedString> out;
        for (const auto& text : InjuryEngine::TakeDeaths()) {
            out.emplace_back(text);
        }
        return out;
    }

    std::vector<RE::Actor*> DeathVictims(RE::StaticFunctionTag*)
    {
        return InjuryEngine::DeathVictims();
    }

    std::vector<RE::Actor*> DeathAttackers(RE::StaticFunctionTag*)
    {
        return InjuryEngine::DeathAttackers();
    }

    std::vector<RE::BSFixedString> DeathSources(RE::StaticFunctionTag*)
    {
        std::vector<RE::BSFixedString> out;
        for (const auto& id : InjuryEngine::DeathSources()) {
            out.emplace_back(id);
        }
        return out;
    }

    RE::BSFixedString DeathText(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::Actor* attacker, RE::Actor* victim, std::int32_t part)
    {
        return InjuryEngine::DeathText(sourceId.c_str(), attacker, victim, part);
    }

    std::vector<std::int32_t> TakeSyncEvents(RE::StaticFunctionTag*)
    {
        return InjuryEngine::TakeSyncEvents();
    }

    std::vector<std::int32_t> SyncHealth(RE::StaticFunctionTag*)
    {
        auto result = InjuryEngine::SyncHealth();
        Overlay::Notify();
        return result;
    }

    std::vector<RE::Actor*> SyncActors(RE::StaticFunctionTag*)
    {
        return InjuryEngine::SyncActors();
    }

    std::vector<RE::Actor*> SyncCasters(RE::StaticFunctionTag*)
    {
        return InjuryEngine::SyncCasters();
    }

    std::int32_t TrackedCount(RE::StaticFunctionTag*)
    {
        return InjuryEngine::TrackedCount();
    }

    RE::BSFixedString PartName(RE::StaticFunctionTag*, std::int32_t part)
    {
        return InjuryEngine::PartName(part);
    }

    RE::BSFixedString PartNameFor(RE::StaticFunctionTag*, RE::Actor* actor, std::int32_t part)
    {
        return InjuryEngine::PartNameFor(actor, part);
    }

    RE::BSFixedString SourceId(RE::StaticFunctionTag*, std::int32_t source)
    {
        return InjuryEngine::SourceId(source);
    }

    std::int32_t SourceCount(RE::StaticFunctionTag*)
    {
        return InjuryEngine::SourceCount();
    }

    // True for a torture type (model "torture": whipping, pinching, ...), false for real damage or unknown ids.
    bool IsTorture(RE::StaticFunctionTag*, RE::BSFixedString sourceId)
    {
        return InjuryConfig::IsTorture(InjuryConfig::IndexOf(sourceId.c_str()));
    }

    // action.alias ("whip") or the source id itself ("whipping"), torture sources only.
    RE::BSFixedString SourceOfAlias(RE::StaticFunctionTag*, RE::BSFixedString alias)
    {
        if (alias.empty()) {
            return "";
        }
        for (int i = 0; i < InjuryConfig::SourceCount(); ++i) {
            if (!InjuryConfig::IsTorture(i)) {
                continue;
            }
            const auto* s = InjuryConfig::Find(i);
            if (!s) {
                continue;
            }
            if (InjuryConfig::IEquals(s->id, alias.c_str()) || InjuryConfig::IEquals(InjuryConfig::Str(i, "action.alias"), alias.c_str())) {
                return s->id;
            }
        }
        return "";
    }

    RE::BSFixedString ActionAliases(RE::StaticFunctionTag*)
    {
        struct Item
        {
            float order;
            int index;
            std::string alias;
        };
        std::vector<Item> items;
        for (int i = 0; i < InjuryConfig::SourceCount(); ++i) {
            if (!InjuryConfig::IsTorture(i)) {
                continue;
            }
            const std::string alias = InjuryConfig::Str(i, "action.alias");
            if (alias.empty()) {
                continue;
            }
            items.push_back({ InjuryConfig::Number(i, "action.order", 1000.0f), i, alias });
        }
        std::ranges::sort(items, [](const Item& a, const Item& b) {
            return a.order < b.order || (a.order == b.order && a.index < b.index);
        });
        std::string out;
        for (const auto& item : items) {
            if (!out.empty()) {
                out += '|';
            }
            out += item.alias;
        }
        return out;
    }

    RE::BSFixedString GetStateJson(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::StateJson(actor);
    }

    // SkyrimNetApi.PatchConfig JSON for one bool setting: "a.b.c", true -> {"a":{"b":{"c":true}}}. Built here because
    // the Papyrus compiler keeps \" in string literals verbatim and a short "true" literal comes back as "TRUE"
    // (case-insensitive string interning). Setting keys are lowercase, so the path is lowercased.
    RE::BSFixedString ConfigPatchBool(RE::StaticFunctionTag*, RE::BSFixedString path, bool value)
    {
        std::string text = path.c_str() ? path.c_str() : "";
        std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::vector<std::string> keys;
        for (std::size_t start = 0; start <= text.size();) {
            const auto dot = text.find('.', start);
            const auto end = dot == std::string::npos ? text.size() : dot;
            if (end > start) {
                keys.push_back(text.substr(start, end - start));
            }
            start = end + 1;
        }
        if (keys.empty()) {
            return "";
        }
        nlohmann::json patch = value;
        for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
            patch = nlohmann::json{ { *it, std::move(patch) } };
        }
        return patch.dump();
    }

    RE::BSFixedString PartPointsJson(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::PartPointsJson(actor);
    }

    RE::BSFixedString HitText(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::Actor* attacker, RE::Actor* victim,
        std::int32_t mask, std::int32_t level, std::int32_t count, bool noCause, bool unarmedForm)
    {
        return InjuryEngine::HitText(sourceId.c_str(), attacker, victim, mask, level, count, noCause, unarmedForm);
    }

    std::int32_t HitCount(RE::StaticFunctionTag*, std::int32_t index)
    {
        return InjuryEngine::HitCount(static_cast<std::size_t>(index));
    }

    void QueueHit(RE::StaticFunctionTag*, RE::Actor* victim, RE::Actor* attacker, std::int32_t code)
    {
        InjuryEngine::QueueHit(victim, attacker, code);
    }

    bool HitUnarmed(RE::StaticFunctionTag*, std::int32_t index)
    {
        return InjuryEngine::HitUnarmed(static_cast<std::size_t>(index));
    }

    void LogLine(RE::StaticFunctionTag*, RE::BSFixedString kind, RE::BSFixedString narrationType, RE::BSFixedString sessionType,
        RE::BSFixedString text)
    {
        InjuryEngine::LogLine(kind.c_str(), narrationType.c_str(), sessionType.c_str(), text.c_str());
    }

    RE::BSFixedString LevelText(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::Actor* victim, std::int32_t level)
    {
        return InjuryEngine::LevelText(sourceId.c_str(), victim, level);
    }

    RE::BSFixedString HealMapText(RE::StaticFunctionTag*, RE::Actor* victim)
    {
        return InjuryEngine::HealMapText(victim);
    }

    RE::BSFixedString SourceHealText(RE::StaticFunctionTag*, std::int32_t kind, std::int32_t source, std::int32_t percent,
        RE::Actor* caster, RE::Actor* target)
    {
        return InjuryEngine::SourceHealText(kind, source, percent, caster, target);
    }

    RE::BSFixedString SourceHealGroupText(RE::StaticFunctionTag*, std::int32_t source, RE::Actor* caster, std::vector<RE::TESForm*> targets)
    {
        std::vector<RE::Actor*> actors;
        for (auto* form : targets) {
            if (auto* actor = form ? form->As<RE::Actor>() : nullptr) {
                actors.push_back(actor);
            }
        }
        return InjuryEngine::SourceHealGroupText(source, caster, actors);
    }

    RE::TESForm* HealItem(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        const auto id = InjuryEngine::HealItem(actor);
        return id ? RE::TESForm::LookupByID(id) : nullptr;
    }

    RE::BSFixedString ActionText(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::BSFixedString path, RE::Actor* speaker,
        RE::Actor* target, std::int32_t count)
    {
        return InjuryEngine::ActionText(sourceId.c_str(), path.c_str(), speaker, target, count);
    }

    RE::BSFixedString SceneText(RE::StaticFunctionTag*, RE::BSFixedString phase, std::vector<RE::TESForm*> attackers,
        std::vector<RE::TESForm*> victims, std::vector<RE::BSFixedString> sources, std::vector<std::int32_t> masks,
        std::vector<std::int32_t> levels)
    {
        std::vector<std::string> ids;
        for (const auto& id : sources) {
            ids.emplace_back(id.c_str());
        }
        std::vector<RE::Actor*> atk;
        std::vector<RE::Actor*> vic;
        for (auto* form : attackers) {
            atk.push_back(form ? form->As<RE::Actor>() : nullptr);
        }
        for (auto* form : victims) {
            vic.push_back(form ? form->As<RE::Actor>() : nullptr);
        }
        return InjuryEngine::SceneText(phase.c_str(), atk, vic, ids, masks, levels);
    }

    // Raw JSON string at a dotted path of injuries/<source>.json ("" when absent), no placeholders replaced.
    RE::BSFixedString Text(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::BSFixedString path)
    {
        return InjuryConfig::Str(InjuryConfig::IndexOf(sourceId.c_str()), path.c_str());
    }

    std::int32_t TextCount(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::BSFixedString path)
    {
        return InjuryConfig::Count(InjuryConfig::IndexOf(sourceId.c_str()), path.c_str());
    }

    float Number(RE::StaticFunctionTag*, RE::BSFixedString sourceId, RE::BSFixedString path, float fallback)
    {
        return InjuryConfig::Number(InjuryConfig::IndexOf(sourceId.c_str()), path.c_str(), fallback);
    }

    void SetHoursPerPoint(RE::StaticFunctionTag*, float hours)
    {
        InjuryEngine::SetHoursPerPoint(hours);
    }

    void SetRegenRate(RE::StaticFunctionTag*, float percent)
    {
        InjuryEngine::SetRegenRate(percent);
    }

    void SetUncausedMinPercent(RE::StaticFunctionTag*, float percent)
    {
        InjuryEngine::SetUncausedMinPercent(percent);
    }

    void SetSoilChance(RE::StaticFunctionTag*, float percent)
    {
        InjuryEngine::SetSoilChance(percent);
    }

    void SetInjuryRanges(RE::StaticFunctionTag*, std::int32_t minor, std::int32_t major, std::int32_t severe)
    {
        InjuryEngine::SetInjuryRanges(minor, major, severe);
    }

    void SetOverlayEnabled(RE::StaticFunctionTag*, bool enabled)
    {
        Overlay::SetEnabled(enabled);
    }

    void SetTortureBleedout(RE::StaticFunctionTag*, bool enabled)
    {
        InjuryEngine::SetTortureBleedout(enabled);
    }

    bool IsDowned(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::IsDowned(actor);
    }

    float TortureProgress(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        return InjuryEngine::TortureProgress(actor);
    }

    void SetIncludeSexualParts(RE::StaticFunctionTag*, bool enabled)
    {
        InjuryEngine::SetIncludeSexualParts(enabled);
        Overlay::Notify();
    }

    // "Verbose logging": debug lines in Injury_Engine.log (SKSE::log::debug is dropped at info level).
    void SetVerboseLogging(RE::StaticFunctionTag*, bool enabled)
    {
        const auto level = enabled ? spdlog::level::debug : spdlog::level::info;
        if (auto logger = spdlog::default_logger(); logger && logger->level() != level) {
            logger->set_level(level);
            logger->flush_on(level);
            if (auto event = spdlog::get("event")) {
                event->set_level(level);
                event->flush_on(level);
            }
            SKSE::log::info("verbose logging {}", enabled ? "on" : "off");
        }
    }

    // Stop_Fighting / Stop_Fighting_by_Yielding / Start_Fighting (Injury_Engine_Actions). Truce answers: TakeTruces
    // fills the buffer that TruceSpeakers / TruceTargets / TruceAccepted / TruceYields read (parallel, same index).
    std::vector<TruceDecision::Answer> g_truces;

    void AskTruce(RE::StaticFunctionTag*, RE::Actor* speaker, RE::Actor* target, bool yield)
    {
        TruceDecision::Ask(speaker, target, yield);
    }

    std::int32_t TakeTruces(RE::StaticFunctionTag*)
    {
        g_truces = TruceDecision::Take();
        return static_cast<std::int32_t>(g_truces.size());
    }

    std::vector<RE::Actor*> TruceSpeakers(RE::StaticFunctionTag*)
    {
        std::vector<RE::Actor*> out;
        for (const auto& t : g_truces) {
            out.push_back(RE::TESForm::LookupByID<RE::Actor>(t.speaker));
        }
        return out;
    }

    std::vector<RE::Actor*> TruceTargets(RE::StaticFunctionTag*)
    {
        std::vector<RE::Actor*> out;
        for (const auto& t : g_truces) {
            out.push_back(RE::TESForm::LookupByID<RE::Actor>(t.target));
        }
        return out;
    }

    std::vector<std::int32_t> TruceAccepted(RE::StaticFunctionTag*)
    {
        std::vector<std::int32_t> out;
        for (const auto& t : g_truces) {
            out.push_back(t.accepted ? 1 : 0);
        }
        return out;
    }

    std::vector<std::int32_t> TruceYields(RE::StaticFunctionTag*)
    {
        std::vector<std::int32_t> out;
        for (const auto& t : g_truces) {
            out.push_back(t.yielded ? 1 : 0);
        }
        return out;
    }

    void ForgetCalm(RE::StaticFunctionTag*, RE::Actor* a, RE::Actor* b)
    {
        Classifier::ForgetCalm(a, b);
    }

    void StopFighting(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        Classifier::StopFighting(actor);
    }

    void NoteTruce(RE::StaticFunctionTag*, RE::Actor* a, RE::Actor* b, float untilGameTime)
    {
        Classifier::NoteTruce(a, b, untilGameTime);
    }

    void ForgetTruces(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        Classifier::ForgetTruces(actor);
    }

    void Forget(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        InjuryEngine::Forget(actor);
        Overlay::Notify();
    }

    // Running tortures: the strike chain (StrikeChain.h)
    void StartStrikes(RE::StaticFunctionTag*, RE::Actor* attacker, RE::Actor* victim, bool whip, RE::SpellItem* spell, float reach, std::int32_t maxSwings)
    {
        StrikeChain::Start(attacker, victim, whip, spell, reach, maxSwings);
    }

    void StopStrikes(RE::StaticFunctionTag*, RE::Actor* attacker)
    {
        StrikeChain::Stop(attacker);
    }

    bool IsStriking(RE::StaticFunctionTag*, RE::Actor* attacker)
    {
        return StrikeChain::IsStriking(attacker);
    }

    // True while the actor's attack (any swing, bash or draw-attack) is not over: TortureSlot.Finish waits for it
    // before swapping the hands back, else the open swing lands with the restored weapon (a real, hostile hit).
    bool IsSwinging(RE::StaticFunctionTag*, RE::Actor* a)
    {
        if (!a) {
            return false;
        }
        const auto* state = a->AsActorState();
        return state && state->GetAttackState() != RE::ATTACK_STATE_ENUM::kNone;
    }

    void ResetLanded(RE::StaticFunctionTag*, RE::Actor* attacker)
    {
        StrikeChain::ResetLanded(attacker);
    }

    bool HasLanded(RE::StaticFunctionTag*, RE::Actor* attacker)
    {
        return StrikeChain::HasLanded(attacker);
    }

    std::int32_t SwingCount(RE::StaticFunctionTag*, RE::Actor* attacker)
    {
        return StrikeChain::SwingCount(attacker);
    }

    std::vector<RE::Actor*> TakeLashes(RE::StaticFunctionTag*)
    {
        return StrikeChain::TakeLashes();
    }
}

bool Register_Engine_Functions(RE::BSScript::IVirtualMachine* a_vm)
{
    constexpr std::string_view s = "Injury_Engine_Engine";
    a_vm->RegisterFunction("Hit", s, Hit);
    a_vm->RegisterFunction("HitPart", s, HitPart);
    a_vm->RegisterFunction("RealHit", s, RealHit);
    a_vm->RegisterFunction("RealHitQuiet", s, RealHitQuiet);
    a_vm->RegisterFunction("HasHealth", s, HasHealth);
    a_vm->RegisterFunction("HealPart", s, HealPart);
    a_vm->RegisterFunction("PartIndex", s, PartIndex);
    a_vm->RegisterFunction("HasOpenWounds", s, HasOpenWounds);
    a_vm->RegisterFunction("IsHealing", s, IsHealing);
    a_vm->RegisterFunction("TakeHits", s, TakeHits);
    a_vm->RegisterFunction("HitVictims", s, HitVictims);
    a_vm->RegisterFunction("HitAttackers", s, HitAttackers);
    a_vm->RegisterFunction("TakeDeaths", s, TakeDeaths);
    a_vm->RegisterFunction("DeathVictims", s, DeathVictims);
    a_vm->RegisterFunction("DeathAttackers", s, DeathAttackers);
    a_vm->RegisterFunction("DeathSources", s, DeathSources);
    a_vm->RegisterFunction("DeathText", s, DeathText);
    a_vm->RegisterFunction("AskTruce", s, AskTruce);
    a_vm->RegisterFunction("TakeTruces", s, TakeTruces);
    a_vm->RegisterFunction("TruceSpeakers", s, TruceSpeakers);
    a_vm->RegisterFunction("TruceTargets", s, TruceTargets);
    a_vm->RegisterFunction("TruceAccepted", s, TruceAccepted);
    a_vm->RegisterFunction("TruceYields", s, TruceYields);
    a_vm->RegisterFunction("ForgetCalm", s, ForgetCalm);
    a_vm->RegisterFunction("StopFighting", s, StopFighting);
    a_vm->RegisterFunction("NoteTruce", s, NoteTruce);
    a_vm->RegisterFunction("ForgetTruces", s, ForgetTruces);
    a_vm->RegisterFunction("TakeSyncEvents", s, TakeSyncEvents);
    a_vm->RegisterFunction("SyncHealth", s, SyncHealth);
    a_vm->RegisterFunction("SyncActors", s, SyncActors);
    a_vm->RegisterFunction("SyncCasters", s, SyncCasters);
    a_vm->RegisterFunction("TrackedCount", s, TrackedCount);
    a_vm->RegisterFunction("PartName", s, PartName);
    a_vm->RegisterFunction("PartNameFor", s, PartNameFor);
    a_vm->RegisterFunction("SourceId", s, SourceId);
    a_vm->RegisterFunction("SourceCount", s, SourceCount);
    a_vm->RegisterFunction("IsTorture", s, IsTorture);
    a_vm->RegisterFunction("SourceOfAlias", s, SourceOfAlias);
    a_vm->RegisterFunction("ActionAliases", s, ActionAliases);
    a_vm->RegisterFunction("GetStateJson", s, GetStateJson);
    a_vm->RegisterFunction("PartPointsJson", s, PartPointsJson);
    a_vm->RegisterFunction("ConfigPatchBool", s, ConfigPatchBool);
    a_vm->RegisterFunction("HitText", s, HitText);
    a_vm->RegisterFunction("HitUnarmed", s, HitUnarmed);
    a_vm->RegisterFunction("HitCount", s, HitCount);
    a_vm->RegisterFunction("QueueHit", s, QueueHit);
    a_vm->RegisterFunction("LogLine", s, LogLine);
    a_vm->RegisterFunction("LevelText", s, LevelText);
    a_vm->RegisterFunction("HealMapText", s, HealMapText);
    a_vm->RegisterFunction("SourceHealText", s, SourceHealText);
    a_vm->RegisterFunction("SourceHealGroupText", s, SourceHealGroupText);
    a_vm->RegisterFunction("HealItem", s, HealItem);
    a_vm->RegisterFunction("ActionText", s, ActionText);
    a_vm->RegisterFunction("SceneText", s, SceneText);
    a_vm->RegisterFunction("Text", s, Text);
    a_vm->RegisterFunction("TextCount", s, TextCount);
    a_vm->RegisterFunction("Number", s, Number);
    a_vm->RegisterFunction("SetHoursPerPoint", s, SetHoursPerPoint);
    a_vm->RegisterFunction("SetRegenRate", s, SetRegenRate);
    a_vm->RegisterFunction("SetUncausedMinPercent", s, SetUncausedMinPercent);
    a_vm->RegisterFunction("SetSoilChance", s, SetSoilChance);
    a_vm->RegisterFunction("SetInjuryRanges", s, SetInjuryRanges);
    a_vm->RegisterFunction("SetOverlayEnabled", s, SetOverlayEnabled);
    a_vm->RegisterFunction("SetIncludeSexualParts", s, SetIncludeSexualParts);
    a_vm->RegisterFunction("SetTortureBleedout", s, SetTortureBleedout);
    a_vm->RegisterFunction("IsDowned", s, IsDowned);
    a_vm->RegisterFunction("TortureProgress", s, TortureProgress);
    a_vm->RegisterFunction("SetVerboseLogging", s, SetVerboseLogging);
    a_vm->RegisterFunction("Forget", s, Forget);
    a_vm->RegisterFunction("StartStrikes", s, StartStrikes);
    a_vm->RegisterFunction("StopStrikes", s, StopStrikes);
    a_vm->RegisterFunction("IsStriking", s, IsStriking);
    a_vm->RegisterFunction("IsSwinging", s, IsSwinging);
    a_vm->RegisterFunction("SwingCount", s, SwingCount);
    a_vm->RegisterFunction("ResetLanded", s, ResetLanded);
    a_vm->RegisterFunction("HasLanded", s, HasLanded);
    a_vm->RegisterFunction("TakeLashes", s, TakeLashes);
    return true;
}
