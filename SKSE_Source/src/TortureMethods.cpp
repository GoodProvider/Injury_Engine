#include "TortureMethods.h"
#include "InjuryConfig.h"
#include "TruceDecision.h"

#include <array>
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_map>

namespace TortureMethods
{
    namespace
    {
        constexpr const char* kPlugin = "Injury_Engine.esp";
        constexpr RE::FormID kRequireWhipGlobal = 0x801;
        constexpr RE::FormID kPaddedWhip = 0x803;
        constexpr const char* kDomPlugin = "DiaryOfMine.esm";
        constexpr RE::FormID kDomSlap = 0x404724;  // DOMSlap: the slap method swings it
        // DOMPlayerSlaveFaction / DOMShouldHoldWeapons: DOM takes back any weapon equipped on a slave outside the
        // second faction, so such a slave is offered neither whip nor slap (Actions.WeaponsForbidden)
        constexpr RE::FormID kDomSlaveFaction = 0x56C505;
        constexpr RE::FormID kDomHoldWeapons = 0x88C6D9;
        constexpr double kMaxAge = 2.0;  // seconds before a cached entry is refreshed

        struct Method
        {
            const char* name;     // action type / alias
            bool spell;           // fire / frost / shock
            RE::FormID torture;   // Torture spell in Injury_Engine.esp (0 = none)
            RE::FormID vanilla;   // Skyrim.esm spell that also allows it (0 = none)
        };
        // Same order as Injury_Engine_Actions.ALL_METHODS. Only methods a real attack animation carries are offered:
        // pinching / pulling stay injury sources (External_Torture, SkyrimNet_SexLab) but are never listed.
        constexpr std::array<Method, 6> kMethods{ {
            { "whip", false, 0, 0 },
            { "slap", false, 0, 0 },
            { "punch", false, 0, 0 },
            { "fire", true, 0x816, 0x012FCD },
            { "frost", true, 0x817, 0x02B96B },
            { "shock", true, 0x818, 0x02DD2A },
        } };
        constexpr std::uint32_t kWhipBit = 1u << 0;
        constexpr std::uint32_t kSlapBit = 1u << 1;
        constexpr std::uint32_t kPunchBit = 1u << 2;
        constexpr std::uint32_t kSpellBits = (1u << 3) | (1u << 4) | (1u << 5);

        struct Entry
        {
            std::uint32_t mask = 0;
            double time = -1.0;    // when the mask was read; < 0 = never
            bool pending = false;  // a refresh is queued
        };
        std::mutex g_lock;
        std::unordered_map<RE::FormID, Entry> g_cache;

        double Now()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        bool RequireWhip()
        {
            auto* dh = RE::TESDataHandler::GetSingleton();
            auto* g = dh ? dh->LookupForm<RE::TESGlobal>(kRequireWhipGlobal, kPlugin) : nullptr;
            return g && g->value != 0.0f;  // a float read; safe off the game thread
        }

        // Hand methods: punch always, slap while Diary of Mine's DOMSlap exists (form lookups are safe after kDataLoaded).
        std::uint32_t HandBits()
        {
            auto* dh = RE::TESDataHandler::GetSingleton();
            const bool slap = dh && dh->LookupForm<RE::TESObjectWEAP>(kDomSlap, kDomPlugin);
            return kPunchBit | (slap ? kSlapBit : 0u);
        }

        std::uint32_t DefaultMask()
        {
            return HandBits() | (RequireWhip() ? 0u : kWhipBit);
        }

        // Game thread only.
        std::uint32_t ReadMask(RE::Actor* actor)
        {
            std::uint32_t mask = HandBits();
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!actor || !dh) {
                return mask;
            }
            if (!RequireWhip()) {
                mask |= kWhipBit;
            } else if (auto* whip = dh->LookupForm<RE::TESBoundObject>(kPaddedWhip, kPlugin)) {
                const auto counts = actor->GetInventoryCounts([whip](RE::TESBoundObject& obj) { return &obj == whip; });
                const auto it = counts.find(whip);
                if (it != counts.end() && it->second > 0) {
                    mask |= kWhipBit;
                }
            }
            for (std::size_t i = 0; i < kMethods.size(); ++i) {
                const auto& m = kMethods[i];
                if (!m.spell) {
                    continue;
                }
                auto* torture = dh->LookupForm<RE::SpellItem>(m.torture, kPlugin);
                auto* vanilla = dh->LookupForm<RE::SpellItem>(m.vanilla, "Skyrim.esm");
                if ((torture && actor->HasSpell(torture)) || (vanilla && actor->HasSpell(vanilla))) {
                    mask |= 1u << i;
                }
            }
            auto* slave = dh->LookupForm<RE::TESFaction>(kDomSlaveFaction, kDomPlugin);
            if (slave && actor->IsInFaction(slave)) {
                auto* hold = dh->LookupForm<RE::TESFaction>(kDomHoldWeapons, kDomPlugin);
                if (!hold || !actor->IsInFaction(hold)) {
                    mask &= ~(kWhipBit | kSlapBit);
                }
            }
            return mask;
        }

        void QueueRefresh(RE::FormID id)
        {
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                return;
            }
            tasks->AddTask([id]() {
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
                const std::uint32_t mask = actor ? ReadMask(actor) : DefaultMask();
                std::lock_guard lock(g_lock);
                auto& e = g_cache[id];
                e.mask = mask;
                e.time = Now();
                e.pending = false;
            });
        }

        // Any thread: the cached mask (default before the first refresh); queues a refresh when missing or old.
        std::uint32_t MaskOf(RE::Actor* actor)
        {
            if (!actor) {
                return DefaultMask();
            }
            const RE::FormID id = actor->GetFormID();
            bool queue = false;
            std::uint32_t mask = 0;
            bool known = false;
            {
                std::lock_guard lock(g_lock);
                auto& e = g_cache[id];
                if (e.time >= 0.0) {
                    mask = e.mask;
                    known = true;
                }
                if (!e.pending && (e.time < 0.0 || Now() - e.time > kMaxAge)) {
                    e.pending = true;
                    queue = true;
                }
            }
            if (queue) {
                QueueRefresh(id);
            }
            return known ? mask : DefaultMask();
        }

        // The source a method names (its action.alias, else its id), -1 when not loaded.
        int SourceOf(const char* method)
        {
            for (int i = 0; i < InjuryConfig::SourceCount(); ++i) {
                if (!InjuryConfig::IsTorture(i)) {
                    continue;
                }
                const auto* s = InjuryConfig::Find(i);
                if (s && (InjuryConfig::IEquals(s->id, method) || InjuryConfig::IEquals(InjuryConfig::Str(i, "action.alias"), method))) {
                    return i;
                }
            }
            return -1;
        }

        std::string Methods(std::uint32_t mask)
        {
            std::string out;
            for (std::size_t i = 0; i < kMethods.size(); ++i) {
                if (!(mask & (1u << i)) || SourceOf(kMethods[i].name) < 0) {
                    continue;
                }
                if (!out.empty()) {
                    out += '|';
                }
                out += kMethods[i].name;
            }
            return out;
        }

        std::string Hints(std::uint32_t mask)
        {
            std::string out;
            for (std::size_t i = 0; i < kMethods.size(); ++i) {
                if (!(mask & (1u << i))) {
                    continue;
                }
                const int source = SourceOf(kMethods[i].name);
                if (source < 0) {
                    continue;
                }
                if (!out.empty()) {
                    out += ", ";
                }
                out += kMethods[i].name;
                const std::string hint = InjuryConfig::Str(source, "action.hint");
                if (!hint.empty()) {
                    out += " (" + hint + ")";
                }
            }
            return out;
        }
    }

    void Init()
    {
        using Fn = std::function<std::string(RE::Actor*)>;
        const std::pair<const char*, std::pair<const char*, Fn>> decorators[] = {
            { "injury_engine_torture_methods", { "Torture methods this actor can use now, pipe separated",
                [](RE::Actor* a) { return Methods(MaskOf(a)); } } },
            { "injury_engine_torture_hints", { "Torture methods this actor can use now, each with a short description",
                [](RE::Actor* a) { return Hints(MaskOf(a)); } } },
            { "injury_engine_strike_methods", { "Torture_Target methods (no spells) this actor can use now, pipe separated",
                [](RE::Actor* a) { return Methods(MaskOf(a) & ~kSpellBits); } } },
            { "injury_engine_strike_hints", { "Torture_Target methods (no spells) this actor can use now, described",
                [](RE::Actor* a) { return Hints(MaskOf(a) & ~kSpellBits); } } },
            { "injury_engine_torture_methods_any", { "Torture methods any actor can use (no spells), pipe separated",
                [](RE::Actor*) { return Methods(DefaultMask()); } } },
            { "injury_engine_torture_hints_any", { "Torture methods any actor can use (no spells), described",
                [](RE::Actor*) { return Hints(DefaultMask()); } } },
        };
        for (const auto& [name, rest] : decorators) {
            if (TruceDecision::RegisterDecorator(name, rest.first, rest.second)) {
                SKSE::log::info("decorators: registered {}", name);
            } else {
                SKSE::log::warn("decorators: could not register {} (SkyrimNet API v5+ missing, Debug build, or name taken)", name);
            }
        }
    }

    void Reset()
    {
        std::lock_guard lock(g_lock);
        g_cache.clear();
    }
}
