#include "InjuryEngine.h"

#include "Classifier.h"
#include "InjuryConfig.h"
#include "PrecisionBridge.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <chrono>
#include <climits>
#include <cmath>
#include <format>
#include <mutex>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace InjuryEngine
{
    namespace
    {
        using InjuryConfig::GetBody;
        constexpr int kMaxSources = InjuryConfig::kMaxSources;
        constexpr int kOldHealingMax = 11;  // co-save v2..v4: a torture deficit was healing_max + damage
        constexpr double kSourceLinger = 1.0;  // real seconds a healing source stays active after last seen
        constexpr double kTortureBatchGap = 3.0;  // real seconds idle before the next tick is a new (attacker, victim, source) batch

        struct TortureBatchKey
        {
            RE::FormID victim = 0;
            RE::FormID attacker = 0;
            int source = 0;

            bool operator==(const TortureBatchKey&) const = default;
        };

        struct TortureBatchKeyHash
        {
            std::size_t operator()(const TortureBatchKey& key) const
            {
                return std::hash<RE::FormID>{}(key.victim) ^ (std::hash<RE::FormID>{}(key.attacker) << 1) ^
                       (static_cast<std::size_t>(key.source) << 2);
            }
        };

        double NowRealSeconds()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        // Torture model: torture points per (torture type, part), 0 .. part max. Damage raises them, healing
        // lowers them; the points give the stage (light / medium / severe) and, inverted, the heal level
        // (high / mid / low). A part's torture is the maximum of its types: that alone holds health down and
        // shows on the overlay. Healing a part and real damage replacing torture both lower the maximum by one and
        // clamp every type to it, so a heal costs the health the torture took, mixed types included. A type at 0 on
        // every part is cleared.
        struct Cell
        {
            bool hit = false;
            std::int32_t deficit = 0;  // torture points
        };
        using Torture = std::array<std::array<Cell, kMaxParts>, kMaxSources>;       // [source][part]
        using Real = std::array<std::array<std::int32_t, kMaxParts>, kMaxSources>;  // health model: [source][part] damage

        struct State
        {
            Torture torture{};
            std::array<double, kMaxParts> lastHours{};  // game hours when time was last applied to the part
            Real real{};
            std::int32_t replaced = 0;  // torture damage points replaced by real damage (overlay)
            float carry = 0.0f;         // real damage (health) not yet a whole point
            int group = InjuryConfig::kHumanoid;  // race group (InjuryConfig::GroupOf) when the entry was made; never changes
        };

        // The healing source (spell, staff, potion, ...) currently working on an actor. Transient.
        struct Healer
        {
            RE::ActorHandle caster;
            int source = kSourceNone;
            int startPoints = 0;
            double lastSeen = 0.0;  // real seconds
        };

        struct Event
        {
            RE::FormID actor = 0;
            RE::ActorHandle caster;
            int kind = 0;
            int source = kSourceNone;
            int percent = 0;
            double time = 0.0;  // real seconds the event was queued
        };

        struct HitEntry
        {
            RE::FormID victim = 0;
            RE::ActorHandle attacker;
            int source = 0;
            int mask = 0;
            int level = 0;
            bool fresh = false;
            bool unarmed = false;
            int count = 1;  // hits merged into this entry while it waited
        };

        // The last real (health) hit per victim: a death soon after it is that hit's killing blow.
        struct LastReal
        {
            RE::ActorHandle attacker;
            int source = 0;
            int part = -1;
            bool unarmed = false;
            double when = 0.0;  // real seconds
        };

        struct DeathEntry
        {
            RE::ActorHandle victim;
            RE::ActorHandle attacker;
            int source = 0;
            std::string text;
        };
        constexpr double kDeathWindow = 5.0;  // real seconds from the last real hit to the death (kill moves take a while)

        struct HealthLogEntry
        {
            int part = 0;
            int countBefore = 0;
            int level = 0;
        };

        std::mutex g_lock;
        std::unordered_map<RE::FormID, State> g_actors;
        std::unordered_map<RE::FormID, Healer> g_healers;
        // Last food (or ingredient) that healed each actor, for the food heal line. Kept when the actor is forgotten
        // (the fully healed line comes after). Not saved.
        std::unordered_map<RE::FormID, RE::FormID> g_healFood;
        // heal_feed key ("werewolf", "werebear") of the beast race each actor last fed in, for the feed heal line.
        // Kept like g_healFood. Not saved.
        std::unordered_map<RE::FormID, std::string> g_healFeed;
        // What the last heal start on each actor looked like (item, whether the actor was unhurt), for the group heal
        // line: that line is worded after kHealGroupWindow, when the actor may already be healed or forgotten, so
        // entries are not dropped with the actor but pruned by age in Seen. Not saved.
        struct HealStart
        {
            RE::FormID item = 0;
            bool unhurt = false;
            double time = 0.0;  // real seconds
        };
        constexpr double kHealStartKeep = 30.0;
        std::unordered_map<RE::FormID, HealStart> g_healStart;
        // Heal starts of one cast arrive within a frame or two: they are held this long (real seconds) so the drain
        // hands them over together and Papyrus can narrate them as one line.
        constexpr double kHealGroupWindow = 0.35;
        // Real time of the last heal start on an unhurt actor: ambient healing (other mods' regen spells) must not
        // open a session every few seconds. Not saved.
        std::unordered_map<RE::FormID, double> g_unhurtHealAt;
        constexpr double kUnhurtHealGap = 60.0;
        // heal_events source of each wounded actor at the last sync (HealEventsSource): the fully healed line is worded
        // after the actor's State is gone and its torture cells are cleared. Not erased with the State; not saved.
        std::unordered_map<RE::FormID, int> g_healEventSource;
        std::unordered_map<RE::FormID, float> g_regenBank;  // regen health not yet a whole point
        std::unordered_map<RE::FormID, float> g_healCredit;  // health a healing source restored, not yet a whole point (kept after the session, never taken back as regen)
        // Hooked torture damage (spell ticks) not yet a hit, per actor and source. Kept when the actor is
        // forgotten, so small ticks on an unwounded actor still add up.
        std::unordered_map<RE::FormID, std::array<float, kMaxSources>> g_tortureCarry;
        // Real damage (health) not yet a point on an unwounded actor, whose State is erased after the hit. Used by its
        // next hit, clamped to the health still missing, so regen and healing drain it. Not saved.
        std::unordered_map<RE::FormID, float> g_realCarry;
        std::unordered_map<TortureBatchKey, double, TortureBatchKeyHash> g_tortureBatchLast;  // last tick real time per batch
        // Real seconds of each torture type's last hit per victim (overlay: the bar shows the latest type). Not saved.
        std::unordered_map<RE::FormID, std::array<double, kMaxSources>> g_lastTorture;
        std::vector<Event> g_events;                        // not yet taken by SyncHealth
        std::vector<HitEntry> g_hits;                       // real hits not yet taken by Papyrus
        // Result buffers hold FormIDs, resolved when Papyrus reads them: an actor deleted in between (a summon) must
        // not reach the VM as a dangling pointer.
        std::vector<RE::FormID> g_syncActors;
        std::vector<RE::FormID> g_syncCasters;
        std::vector<RE::FormID> g_hitVictims;
        std::vector<RE::FormID> g_hitAttackers;
        std::vector<bool> g_hitUnarmed;
        std::vector<int> g_hitCounts;
        std::unordered_map<RE::FormID, LastReal> g_lastReal;  // per victim, see LastReal
        std::vector<DeathEntry> g_deaths;                     // killing blows not yet taken by Papyrus
        std::vector<RE::FormID> g_deathVictims;
        std::vector<RE::FormID> g_deathAttackers;
        std::vector<std::string> g_deathSources;
        // Last release time per victim|attacker|source: TakeHits lets one hit per key through per kHitGap.
        std::unordered_map<std::string, std::chrono::steady_clock::time_point> g_hitReleased;
        // Last VisitEffects scan per tracked actor (SyncHealth throttles to once per second).
        std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> g_lastScan;
        // Torture bleedout (setting injury_engine.body.torture_bleedout): actors held in the bleedout idle while torture
        // keeps them at or below body.bleedout_below of max health, and those whose collapse the next scene line still
        // has to mention. Not saved: the next SyncHealth after a load puts them down again.
        std::unordered_set<RE::FormID> g_downed;
        std::unordered_set<RE::FormID> g_collapsePending;
        // Last verbose "downed ... held" line per downed actor (UpdateBleedout, once per 10 s).
        std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> g_downedLog;
        std::atomic<bool> g_bleedoutEnabled{ true };
        // Factions SexLab (SexLabAnimatingFaction) and OStim (OStimActorCountFaction) put scene actors in; resolved
        // once in InitSceneFactions, null when the mod is not installed. A scene actor is never held in our bleedout.
        RE::TESFaction* g_sexLabFaction = nullptr;
        RE::TESFaction* g_ostimFaction = nullptr;
        constexpr std::chrono::milliseconds kHitGap{ 1000 };

        bool InAnimationScene(RE::Actor* actor)
        {
            return actor && ((g_sexLabFaction && actor->IsInFaction(g_sexLabFaction)) ||
                                (g_ostimFaction && actor->IsInFaction(g_ostimFaction)));
        }

        // The actor's group: its tracked entry's (picked when the entry was made, kept until it is forgotten, so a
        // transformation does not remap open wounds), else its race's. Caller holds g_lock.
        int GroupForLocked(RE::Actor* actor)
        {
            if (!actor) {
                return InjuryConfig::kHumanoid;
            }
            const auto it = g_actors.find(actor->GetFormID());
            return it != g_actors.end() ? it->second.group : InjuryConfig::GroupOf(actor);
        }

        int GroupFor(RE::Actor* actor)
        {
            std::lock_guard lock(g_lock);
            return GroupForLocked(actor);
        }

        // Queues a hit for narration. A queued hit of the same victim, attacker and source absorbs it (latest mask / level win).
        // Caller holds g_lock.
        void PushHit(const HitEntry& e)
        {
            for (auto& q : g_hits) {
                if (q.victim == e.victim && q.attacker == e.attacker && q.source == e.source) {
                    q.mask = e.mask;
                    q.level = e.level;
                    q.fresh = q.fresh || e.fresh;
                    q.unarmed = e.unarmed;
                    q.count += e.count;
                    return;
                }
            }
            if (g_hits.size() < 256) {
                g_hits.push_back(e);
            }
        }

        float g_hoursPerPoint = 1.33f;
        float g_regenRate = 75.0f;
        // Injury Ranges (percent of a part's real max): minor / major / severe start here; below minor no stage.
        int g_rangeMinor = 25;
        int g_rangeMajor = 75;
        int g_rangeSevere = 90;

        // Uncaused damage (no attacker, no hit event, no real fall: another mod's script) waits here until it sticks.
        // Not saved. `top`: health before the first chunk; `sum`: damage reported since.
        struct Uncaused
        {
            int source = -1;
            float sum = 0.0f;
            float top = 0.0f;
            double first = 0.0;
        };
        std::unordered_map<RE::FormID, Uncaused> g_uncaused;
        float g_uncausedMinPercent = 5.0f;
        // Setting injury_engine.death.soil_chance (percent, a humanoid's chance); atomic, DeathText runs from the
        // death sink without g_lock.
        std::atomic<float> g_soilChance{ 10.0f };

        // Chance of a death.soil line: the setting times the source's death.soil_scale (weight relative to humanoid,
        // humanoid 1, 0 never), capped at 1.
        float SoilChance(float weight)
        {
            const float percent = g_soilChance.load();
            if (weight <= 0.0f || percent <= 0.0f) {
                return 0.0f;
            }
            return std::min(1.0f, percent / 100.0f * weight);
        }
        constexpr double kUncausedHold = 1.5;  // real seconds before a held chunk is checked
        thread_local int g_internal = 0;  // >0 while the engine itself changes health

        struct InternalScope
        {
            InternalScope() { ++g_internal; }
            ~InternalScope() { --g_internal; }
        };

        // Health changes made while g_lock is held wait here and are applied after the unlock: an engine health call
        // under g_lock can wait on the actor's value lock while a damage hook on another thread holds that and waits
        // for g_lock (freeze). Declare the batch BEFORE the lock_guard so it is destroyed after it. Batches nest: an
        // inner one hands its changes to the outer one.
        struct HealthChange
        {
            RE::FormID id;
            float delta;  // < 0 damage, > 0 restore
        };

        struct HealthBatch;
        thread_local HealthBatch* g_healthBatch = nullptr;

        void ApplyHealth(RE::FormID id, float delta)
        {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || actor->IsDead() || delta == 0.0f) {
                return;
            }
            InternalScope scope;
            if (delta < 0.0f) {
                actor->AsActorValueOwner()->DamageActorValue(RE::ActorValue::kHealth, -delta);
            } else {
                actor->AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, delta);
            }
        }

        struct HealthBatch
        {
            std::vector<HealthChange> changes;
            HealthBatch* outer;

            HealthBatch() : outer(g_healthBatch) { g_healthBatch = this; }
            ~HealthBatch()
            {
                g_healthBatch = outer;
                if (outer) {
                    outer->changes.insert(outer->changes.end(), changes.begin(), changes.end());
                    return;
                }
                for (const auto& c : changes) {
                    ApplyHealth(c.id, c.delta);
                }
            }
            HealthBatch(const HealthBatch&) = delete;
            HealthBatch& operator=(const HealthBatch&) = delete;
        };

        // Changes health now, or after the unlock when a HealthBatch is open on this thread.
        void ChangeHealth(RE::Actor* actor, float delta)
        {
            if (!actor || delta == 0.0f) {
                return;
            }
            if (g_healthBatch) {
                g_healthBatch->changes.push_back({ actor->GetFormID(), delta });
            } else {
                ApplyHealth(actor->GetFormID(), delta);
            }
        }

        // Health changes of this actor queued in the open batches and not applied yet.
        float PendingHealth(RE::FormID id)
        {
            float sum = 0.0f;
            for (const HealthBatch* b = g_healthBatch; b; b = b->outer) {
                for (const auto& c : b->changes) {
                    if (c.id == id) {
                        sum += c.delta;
                    }
                }
            }
            return sum;
        }

        // Health for the wound model: a temporary buff above the permanent max (Fortify Health, Courage) is not
        // healing and not health torture may take (it goes when the buff ends), so health counts at most
        // max - what the Health damage modifier holds; a debuff below that still counts. Pending batch changes included.
        float EffectiveHealth(RE::Actor* actor, float maxHealth)
        {
            auto* av = actor->AsActorValueOwner();
            const float damaged = -actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kHealth);
            return std::min(av->GetActorValue(RE::ActorValue::kHealth), maxHealth - damaged) + PendingHealth(actor->GetFormID());
        }

        double NowHours()
        {
            auto* cal = RE::Calendar::GetSingleton();
            return cal ? static_cast<double>(cal->GetHoursPassed()) : 0.0;
        }

        double NowSeconds()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        // Shared by the damage threads (under g_lock) and the death sink (outside it): std::mt19937 is not thread-safe,
        // so every draw takes its own lock.
        std::mutex g_rngLock;

        std::mt19937& Rng()
        {
            static std::mt19937 rng{ std::random_device{}() };
            return rng;
        }

        int RandomIndex(int count)
        {
            std::lock_guard lock(g_rngLock);
            return std::uniform_int_distribution<int>(0, count - 1)(Rng());
        }

        float RandomFloat(float low, float high)
        {
            std::lock_guard lock(g_rngLock);
            return std::uniform_real_distribution<float>(low, high)(Rng());
        }

        // Papyrus reads of the FormID result buffers above.
        std::vector<RE::Actor*> ResolveActors(const std::vector<RE::FormID>& ids)
        {
            std::vector<RE::Actor*> out;
            out.reserve(ids.size());
            for (const RE::FormID id : ids) {
                out.push_back(id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr);
            }
            return out;
        }

        RE::FormID IdOf(const RE::ActorHandle& handle)
        {
            const auto actor = handle.get();
            return actor ? actor->GetFormID() : 0;
        }

        int WhipIndex()
        {
            return InjuryConfig::WhipIndex();
        }

        std::atomic<bool> g_sexualParts{ false };  // setting "include sexual parts"

        // Parts that new hits, prompts and the overlay use.
        int ActiveParts()
        {
            // core then sexual parts; the lungs are never an active part: only drowning reaches them, through PartActive
            const auto& b = GetBody();
            return g_sexualParts ? b.coreCount + b.sexualCount : b.coreCount;
        }

        bool IsFemale(RE::Actor* actor)
        {
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            return base && base->IsFemale();
        }

        // Only the genital part matching the actor's sex can be wounded.
        bool PartFits(bool female, int part)
        {
            if (part < 0 || part >= kMaxParts) {
                return false;
            }
            const int sex = GetBody().partSex[part];
            return sex == 0 || sex == (female ? 1 : 2);
        }

        // Random pick from candidate parts, weighted by `weight` (body.partWeight: small parts are hit less
        // often; a torture type's part_weights). Every weight 0: an even pick.
        int WeightedPart(const std::array<int, kMaxParts>& candidates, int count, const std::array<float, kMaxParts>& weight)
        {
            float total = 0.0f;
            for (int i = 0; i < count; ++i) {
                total += weight[candidates[i]];
            }
            if (total <= 0.0f) {
                return candidates[RandomIndex(count)];
            }
            float roll = RandomFloat(0.0f, total);
            for (int i = 0; i < count; ++i) {
                roll -= weight[candidates[i]];
                if (roll < 0.0f && weight[candidates[i]] > 0.0f) {
                    return candidates[i];
                }
            }
            for (int i = count - 1; i >= 0; --i) {
                if (weight[candidates[i]] > 0.0f) {
                    return candidates[i];
                }
            }
            return candidates[count - 1];
        }

        // ---- stages and totals -------------------------------------------------------------------------

        int CapacityTorture();

        // Torture stage of a part's torture points: -1 none, 0 light, 1 medium, 2 severe (thresholds scaled by partMax).
        int TortureStage(int damage, int part)
        {
            const auto& b = GetBody();
            if (damage >= b.partSevere[part]) return 2;
            if (damage >= b.partMedium[part]) return 1;
            if (damage >= 1) return 0;
            return -1;
        }

        // Real stage of a part's real points: -1 none (below minor: no narration, not in looks / feels), 0 minor,
        // 1 major, 2 severe, by points / realMax against the Injury Ranges. Lungs: the lung damage as a share of max
        // health (one real point = 1%), any point counts.
        int RealStage(int damage, int part)
        {
            const auto& b = GetBody();
            if (damage <= 0) {
                return -1;
            }
            if (part == b.lungs) {
                const float share = static_cast<float>(damage) / 100.0f;
                if (share >= b.lungSevere) return 2;
                if (share >= b.lungMedium) return 1;
                return 0;
            }
            const int percent = damage * 100 / std::max(1, b.realMax[part]);
            if (percent >= g_rangeSevere) return 2;
            if (percent >= g_rangeMajor) return 1;
            if (percent >= g_rangeMinor) return 0;
            return -1;
        }

        // Heal level of a torture stage (0 light .. 2 severe): 0 high, 1 mid, 2 low.
        constexpr const char* kHealLevels[] = { "high", "mid", "low" };

        // The part's torture: the largest deficit of its types (0 when none is open).
        int PartTorture(const State& st, int part)
        {
            int top = 0;
            for (const auto& source : st.torture) {
                top = std::max(top, source[part].deficit);
            }
            return top;
        }

        // Torture points: the sum over parts of each part's maximum.
        int Deficit(const State& st)
        {
            int total = 0;
            for (int i = 0; i < kMaxParts; ++i) {
                total += PartTorture(st, i);
            }
            return total;
        }

        int SourceDeficit(const State& st, int source)
        {
            int total = 0;
            for (const auto& c : st.torture[source]) {
                total += c.deficit;
            }
            return total;
        }

        bool SourceHit(const State& st, int source)
        {
            return std::ranges::any_of(st.torture[source], [](const Cell& c) { return c.hit; });
        }

        bool AnyTortureHit(const State& st)
        {
            for (int s = 0; s < kMaxSources; ++s) {
                if (SourceHit(st, s)) {
                    return true;
                }
            }
            return false;
        }

        // "whipping:14 slapping:3" for one part (debug log).
        std::string CellsText(const State& st, int part)
        {
            std::string text;
            for (int s = 0; s < kMaxSources; ++s) {
                if (const Cell& c = st.torture[s][part]; c.hit) {
                    const auto* conf = InjuryConfig::Find(s);
                    text += std::format("{}{}:{}", text.empty() ? "" : " ", conf ? conf->id : std::to_string(s), c.deficit);
                }
            }
            return text.empty() ? "none" : text;
        }

        int RealTotal(const State& st)
        {
            int total = 0;
            for (const auto& source : st.real) {
                for (const int d : source) {
                    total += d;
                }
            }
            return total;
        }

        int RealOnPart(const State& st, int part)
        {
            int total = 0;
            for (const auto& source : st.real) {
                total += source[part];
            }
            return total;
        }

        int RealOnSource(const State& st, int source)
        {
            int total = 0;
            for (const int d : st.real[source]) {
                total += d;
            }
            return total;
        }

        bool HasTorture(const State& st)
        {
            return Deficit(st) > 0;
        }

        bool HasOpenDamage(const State& st)
        {
            return Deficit(st) > 0 || RealTotal(st) > 0;
        }

        int TotalPoints(const State& st)
        {
            return Deficit(st) + RealTotal(st);
        }

        bool AnyInjury(const State& st)
        {
            return AnyTortureHit(st) || RealTotal(st) > 0;
        }

        // Torture points of every part an actor has (woundShare of max health); of the sex-specific parts only one
        // sex's are counted (the larger total).
        int CapacityTorture()
        {
            const auto& b = GetBody();
            int total = 0;
            int female = 0;
            int male = 0;
            for (int i = 0; i < ActiveParts(); ++i) {
                (b.partSex[i] == 1 ? female : b.partSex[i] == 2 ? male : total) += b.partMax[i];
            }
            return std::max(1, total + std::max(female, male));
        }

        float RatioTorture(float maxHealth)
        {
            const auto& b = GetBody();
            return b.woundShare * maxHealth / static_cast<float>(CapacityTorture());
        }

        // One real point: 1% of max health on any part.
        float RatioReal(float maxHealth)
        {
            return maxHealth / 100.0f;
        }

        // Health missing in percent of max health (what the Health damage modifier holds; torture holds count too).
        float MissingPercent(RE::Actor* actor, float maxHealth, float extra)
        {
            const float missing = -actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kHealth) + extra;
            return maxHealth > 0.0f ? std::clamp(missing / maxHealth * 100.0f, 0.0f, 100.0f) : 0.0f;
        }

        // Real points each part may hold while `missing` percent of max health is gone: no part holds a larger share
        // of its real max than the body has lost (lungs: no cap).
        std::array<int, kMaxParts> RealCaps(float missing)
        {
            const auto& b = GetBody();
            std::array<int, kMaxParts> caps{};
            for (int i = 0; i < b.partCount; ++i) {
                caps[i] = i == b.lungs ? std::numeric_limits<int>::max()
                                          : std::clamp(static_cast<int>(std::floor(missing * b.realMax[i] / 100.0f + 1e-3f)), 0, b.realMax[i]);
            }
            return caps;
        }

        // Health the wounds hold health down to (torture never takes more than the floor allows).
        float WoundedLevel(const State& st, float maxHealth)
        {
            float level = maxHealth - Deficit(st) * RatioTorture(maxHealth) - RealTotal(st) * RatioReal(maxHealth);
            if (HasTorture(st)) {
                level = std::max(level, GetBody().floor * maxHealth);
            }
            return std::max(level, 0.0f);
        }

        // ---- torture model -----------------------------------------------------------------------------

        // Clamps every type on `part` to `top`.
        void ClampPartTorture(State& st, int part, int top)
        {
            for (auto& source : st.torture) {
                source[part].deficit = std::min(source[part].deficit, top);
            }
        }

        // Lowers the part's maximum by `points` and clamps every type to it (healing: game time, a healing source).
        // Returns true if anything changed.
        bool HealTortureCells(State& st, int part, int points)
        {
            const int top = PartTorture(st, part);
            if (top <= 0) {
                return false;
            }
            ClampPartTorture(st, part, std::max(0, top - points));
            return true;
        }

        // Spend elapsed heal points per part: the part's maximum drops by that amount.
        void Advance(State& st, double now)
        {
            const double step = g_hoursPerPoint;
            for (int i = 0; i < kMaxParts; ++i) {
                double& last = st.lastHours[i];
                if (PartTorture(st, i) == 0 || now < last) {
                    last = now;
                    continue;
                }
                const int points = static_cast<int>(std::floor((now - last) / step));
                if (points <= 0) {
                    continue;
                }
                last += points * step;
                HealTortureCells(st, i, points);
            }
        }

        // One torture point healed on a random part that still needs it (its maximum drops by one).
        // False when nothing is left. only >= 0: that part alone.
        bool HealTorturePoint(State& st, double now, int only = -1)
        {
            std::array<int, kMaxParts> open{};
            int count = 0;
            for (int i = 0; i < kMaxParts; ++i) {
                if ((only < 0 || i == only) && PartTorture(st, i) > 0) {
                    open[count++] = i;
                }
            }
            if (count == 0) {
                return false;
            }
            const int index = open[RandomIndex(count)];
            HealTortureCells(st, index, 1);
            st.lastHours[index] = now;
            return true;
        }

        // The part still holds health down (some type has damage or missing healing points).
        bool TortureOpen(const State& st, int part)
        {
            return PartTorture(st, part) > 0;
        }

        // A real hit replaces one torture point on this part: the part's maximum drops by one and every type
        // above the new maximum is clamped to it. True if one was replaced.
        bool ReplaceTorturePoint(State& st, int part)
        {
            const int top = PartTorture(st, part);
            if (top <= 0) {
                return false;
            }
            ++st.replaced;
            ClampPartTorture(st, part, top - 1);
            return true;
        }

        // Clears each torture type that has healed (or been replaced) on every part it touched.
        void ClearTortureIfDone(State& st)
        {
            for (int s = 0; s < kMaxSources; ++s) {
                if (!SourceHit(st, s) || SourceDeficit(st, s) > 0) {
                    continue;
                }
                st.torture[s].fill(Cell{});
            }
            if (!AnyTortureHit(st)) {
                st.replaced = 0;
            }
        }

        // The active parts a torture type lands on for this actor: the parts it fits with part_weights above 0;
        // a type that lands on none of them reaches every part it fits, by the body's weights. `weight` gets the
        // weights to pick by.
        std::array<bool, kMaxParts> SourceReach(int source, bool female, const std::array<float, kMaxParts>*& weight)
        {
            const auto& body = GetBody();
            const auto* conf = InjuryConfig::Find(source);
            weight = conf ? &conf->partWeight : &body.partWeight;
            std::array<bool, kMaxParts> reach{};
            bool any = false;
            for (int i = 0; i < ActiveParts(); ++i) {
                reach[i] = PartFits(female, i) && (*weight)[i] > 0.0f;
                any = any || reach[i];
            }
            if (!any) {
                weight = &body.partWeight;
                for (int i = 0; i < ActiveParts(); ++i) {
                    reach[i] = PartFits(female, i);
                }
            }
            return reach;
        }

        // The torture type the overlay bar shows: the open type (points left) hit most recently; without hit
        // times (after a load) the one with the most points. -1 when none is open.
        int OverlaySource(const State& st, RE::FormID id)
        {
            const auto times = g_lastTorture.find(id);
            int best = -1;
            double bestTime = -1.0;
            int bestPoints = 0;
            for (int s = 0; s < kMaxSources; ++s) {
                const int points = SourceDeficit(st, s);
                if (!SourceHit(st, s) || points <= 0 || !InjuryConfig::Find(s)) {
                    continue;
                }
                const double when = times != g_lastTorture.end() ? times->second[s] : 0.0;
                if (best < 0 || when > bestTime || (when == bestTime && points > bestPoints)) {
                    best = s;
                    bestTime = when;
                    bestPoints = points;
                }
            }
            return best;
        }

        // One torture hit of `source` on `part` (-1 or a part the actor can't take: weighted random by the
        // type's part_weights, full parts skipped while another can take a point). Takes the health the part's new maximum holds down. Caller holds g_lock.
        // Returns the hit code; `index` gets the part.
        std::int32_t TortureHit(RE::Actor* actor, RE::Actor* attacker, State& st, int source, int part, double now, int& index, float amount);

        // ---- real (health model) -----------------------------------------------------------------------

        // Torture fullness: the part's torture points plus its real points in torture units (by health worth)
        // reach the part's torture max.
        bool PartFullTorture(const State& st, int part)
        {
            const auto& b = GetBody();
            const int real = RealOnPart(st, part);
            const int realAsTorture =
                real > 0 ? static_cast<int>(std::ceil(real * CapacityTorture() / (100.0f * std::max(0.01f, b.woundShare)) - 1e-3f)) : 0;
            return PartTorture(st, part) + realAsTorture >= b.partMax[part];
        }

        // Real fullness: the part holds its cap (RealCaps) in real points.
        bool PartFullReal(const State& st, int part, const std::array<int, kMaxParts>& caps)
        {
            return part != GetBody().lungs && RealOnPart(st, part) >= caps[part];  // lungs have no cap
        }

        // Real damage may land here: an active part (or the lungs) that fits the actor's sex.
        bool PartActive(int part, bool female)
        {
            return part >= 0 && (part < ActiveParts() || part == GetBody().lungs) && PartFits(female, part);
        }

        // The part a real attack of a source with these part weights lands on (only active parts weighted above 0:
        // the body's weights for most sources, the lungs alone for drowning): a weighted random tortured part that
        // can still take a point (converting torture damage frees room), else a weighted random part not at max
        // damage (caps: RealCaps); -1 when every part is full. canReplace: what is left of the attack can still replace a torture
        // point. Without it a tortured part at max damage can take nothing, and picking it again would never end
        // the OnDamage loop (a frozen game: it runs on the actor-update threads with g_lock held).
        int PickPart(const State& st, bool female, const std::array<float, kMaxParts>& weight, bool canReplace,
            const std::array<int, kMaxParts>& caps)
        {
            std::array<int, kMaxParts> open{};
            int count = 0;
            const int partCount = GetBody().partCount;
            for (int i = 0; i < partCount; ++i) {
                if (weight[i] > 0.0f && PartActive(i, female) && TortureOpen(st, i) && (canReplace || !PartFullReal(st, i, caps))) {
                    open[count++] = i;
                }
            }
            if (count == 0) {
                for (int i = 0; i < partCount; ++i) {
                    if (weight[i] > 0.0f && PartActive(i, female) && !PartFullReal(st, i, caps)) {
                        open[count++] = i;
                    }
                }
            }
            return count > 0 ? WeightedPart(open, count, weight) : -1;
        }

        // Graph spill (body.json "links"): the open part nearest to `from` by link count. At that distance a small
        // part sitting on `from` (body.json "within") wins, then a part on `side` (1 left, 2 right; 0 none), then a `prefer` part (real damage: a tortured part it can replace),
        // then a weighted pick. -1 without a graph or when no open part is linked to `from`.
        int NearestOpen(int from, int side, const std::array<bool, kMaxParts>& open, const std::array<bool, kMaxParts>* prefer,
            const std::array<float, kMaxParts>& weight)
        {
            const auto& body = GetBody();
            if (!body.hasGraph || from < 0 || from >= body.partCount) {
                return -1;
            }
            int best = INT_MAX;
            for (int i = 0; i < body.partCount; ++i) {
                if (open[i] && body.dist[from][i] > 0) {
                    best = std::min(best, static_cast<int>(body.dist[from][i]));
                }
            }
            if (best == INT_MAX) {
                return -1;
            }
            std::array<int, kMaxParts> ring{};
            int count = 0;
            for (int i = 0; i < body.partCount; ++i) {
                if (open[i] && body.dist[from][i] == best) {
                    ring[count++] = i;
                }
            }
            // narrow by same side, then by prefer, each only when it leaves someone
            const auto narrow = [&](auto&& keep) {
                std::array<int, kMaxParts> kept{};
                int n = 0;
                for (int k = 0; k < count; ++k) {
                    if (keep(ring[k])) {
                        kept[n++] = ring[k];
                    }
                }
                if (n > 0) {
                    ring = kept;
                    count = n;
                }
            };
            narrow([&](int i) { return body.within[i] == from; });  // from's own small parts first (back -> nipples, face -> lips)
            if (side != 0) {
                narrow([&](int i) { return body.side[i] == side; });
            }
            if (prefer) {
                narrow([&](int i) { return (*prefer)[i]; });
            }
            return WeightedPart(ring, count, weight);
        }

        // The side an attack started on: the part's own side, else the side it carried in.
        int SideOf(int part, int carried)
        {
            const auto& body = GetBody();
            return part >= 0 && part < body.partCount && body.side[part] != 0 ? body.side[part] : carried;
        }

        // A real attack whose part `from` is full moves on: the nearest open part in the graph (the same filters as
        // PickPart; a tortured part it can replace wins a tie after distance and side), else PickPart's random choice.
        int SpillPart(const State& st, bool female, const std::array<float, kMaxParts>& weight, bool canReplace,
            const std::array<int, kMaxParts>& caps, int from, int side, RE::FormID id, std::string_view sourceId)
        {
            const auto& body = GetBody();
            if (body.hasGraph && from >= 0) {
                std::array<bool, kMaxParts> open{};
                std::array<bool, kMaxParts> tortured{};
                for (int i = 0; i < body.partCount; ++i) {
                    if (weight[i] > 0.0f && PartActive(i, female)) {
                        const bool replace = canReplace && TortureOpen(st, i);
                        open[i] = replace || !PartFullReal(st, i, caps);
                        tortured[i] = open[i] && TortureOpen(st, i);
                    }
                }
                const int to = NearestOpen(from, side, open, &tortured, weight);
                if (to >= 0) {
                    SKSE::log::debug("spill {:08X} {}: {} full -> {} (dist {}, {})", id, sourceId, body.partName[from], body.partName[to],
                        body.dist[from][to], body.within[to] == from ? "subpart" : side != 0 && body.side[to] == side ? "same side" : "any");
                    return to;
                }
            }
            return PickPart(st, female, weight, canReplace, caps);
        }

        // One real point healed on a random (source, part) that has damage. False when nothing is left.
        bool HealRealPoint(State& st)
        {
            std::array<std::pair<int, int>, kMaxSources * kMaxParts> open{};
            int count = 0;
            for (int s = 0; s < kMaxSources; ++s) {
                for (int p = 0; p < kMaxParts; ++p) {
                    if (st.real[s][p] > 0) {
                        open[count++] = { s, p };
                    }
                }
            }
            if (count == 0) {
                return false;
            }
            const auto [source, part] = open[RandomIndex(count)];
            --st.real[source][part];
            return true;
        }

        // Real points must fit the health actually missing: each part is clamped to its cap (RealCaps), and the real
        // points together never hold more health than is missing beyond the torture hold. Runs after ConvertHealth
        // (which heals by excess health), so it mostly clamps parts once regen or healing lowered the missing health,
        // and fixes old saves on the first SyncHealth after a load.
        void FitRealToHealth(RE::Actor* actor, State& st)
        {
            if (RealTotal(st) <= 0) {
                return;
            }
            const float maxHealth = actor->AsActorValueOwner()->GetPermanentActorValue(RE::ActorValue::kHealth);
            if (maxHealth <= 0.0f) {
                return;
            }
            const float missing = MissingPercent(actor, maxHealth, -PendingHealth(actor->GetFormID()));
            const auto caps = RealCaps(missing);
            int trimmed = 0;
            for (int part = 0; part < kMaxParts; ++part) {
                while (RealOnPart(st, part) > caps[part]) {
                    int top = 0;
                    for (int s = 1; s < kMaxSources; ++s) {
                        if (st.real[s][part] > st.real[top][part]) {
                            top = s;
                        }
                    }
                    --st.real[top][part];
                    ++trimmed;
                }
            }
            const float held = std::max(0.0f, missing - Deficit(st) * RatioTorture(maxHealth) * 100.0f / maxHealth);
            const int limit = static_cast<int>(std::floor(held + 1e-3f));
            while (RealTotal(st) > limit && HealRealPoint(st)) {
                ++trimmed;
            }
            if (trimmed > 0) {
                SKSE::log::debug("fit {:08X}: {} real points trimmed (missing {:.1f}%, real points left {})", actor->GetFormID(), trimmed,
                    missing, RealTotal(st));
            }
        }

        // ---- healing sources, events -------------------------------------------------------------------

        int Percent(const Healer& healer, int points)
        {
            if (healer.startPoints <= 0) {
                return 100;
            }
            return std::clamp(100 * (healer.startPoints - points) / healer.startPoints, 0, 100);
        }

        Healer* ActiveHealer(RE::FormID id, double now)
        {
            const auto it = g_healers.find(id);
            if (it == g_healers.end() || now - it->second.lastSeen >= kSourceLinger) {
                return nullptr;
            }
            return &it->second;
        }

        void PushEvent(RE::FormID id, int kind, const Healer* healer, int percent)
        {
            Event e;
            e.actor = id;
            e.kind = kind;
            e.percent = percent;
            e.time = NowSeconds();
            if (healer) {
                e.caster = healer->caster;
                e.source = healer->source;
            }
            g_events.push_back(e);
        }

        // Sends BleedOutStart / BleedOutStop to a living actor's behavior graph on the game thread. `hold`: only
        // when the graph agrees with the change (start: the AI stood the actor up; stop: it is still bleeding out).
        // A start never reaches an actor a SexLab / OStim scene took in the meantime.
        void SendBleedout(RE::FormID id, bool start, bool hold = false)
        {
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([id, start, hold]() {
                    auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
                    if (!actor || actor->IsDead() || !actor->Is3DLoaded()) {
                        return;
                    }
                    if (start && InAnimationScene(actor)) {
                        return;
                    }
                    if (hold) {
                        bool down = false;
                        if (!actor->GetGraphVariableBool("IsBleedingOut", down) || down == start) {
                            return;
                        }
                        if (start) {
                            SKSE::log::debug("downed {:08X} stood up, back into bleedout", id);
                        }
                    }
                    actor->NotifyAnimationGraph(start ? "BleedOutStart" : "BleedOutStop");
                });
            }
        }

        // Lets a downed actor get up (healed above the threshold, forgotten, setting off). Caller holds g_lock.
        void ReleaseDowned(RE::FormID id)
        {
            g_collapsePending.erase(id);
            g_downedLog.erase(id);
            if (g_downed.erase(id)) {
                SendBleedout(id, false);
            }
        }

        void Erase(RE::FormID id)
        {
            ReleaseDowned(id);
            g_actors.erase(id);
            g_healers.erase(id);
            g_unhurtHealAt.erase(id);
            g_regenBank.erase(id);
            g_healCredit.erase(id);
            g_lastScan.erase(id);
            g_lastTorture.erase(id);
            g_realCarry.erase(id);
        }

        // Applies time to the actor's entry; drops it when every injury is healed (queuing kFullyHealed) or
        // the actor is dead. Returns the entry or nullptr. Caller holds g_lock.
        State* Current(RE::Actor* actor, double now)
        {
            const RE::FormID id = actor->GetFormID();
            const auto it = g_actors.find(id);
            if (it == g_actors.end()) {
                return nullptr;
            }
            State& st = it->second;
            InjuryConfig::SetGroup(st.group);  // callers hold a GroupScope
            Advance(st, now);
            if (actor->IsDead()) {
                SKSE::log::info("forget {:08X} (dead)", id);
                Erase(id);
                return nullptr;
            }
            ClearTortureIfDone(st);
            if (!AnyInjury(st)) {
                SKSE::log::info("forget {:08X} (healed)", id);
                PushEvent(id, kFullyHealed, ActiveHealer(id, NowSeconds()), 100);
                Erase(id);
                return nullptr;
            }
            return &st;
        }

        // The actor's entry, made in the thread's current group when there is none. Caller holds g_lock.
        State& Track(RE::Actor* actor, State* existing)
        {
            if (existing) {
                return *existing;
            }
            State& st = g_actors[actor->GetFormID()];
            st.group = InjuryConfig::CurrentGroup();
            return st;
        }

        // A part index from Papyrus (PartIndex resolves names in the humanoid body) in the current group: the same
        // part name, else the first part of the same region ("face" -> "muzzle"), else -1 (random).
        int TranslatePart(int part)
        {
            const int group = InjuryConfig::CurrentGroup();
            if (part < 0 || group == InjuryConfig::kHumanoid) {
                return part;
            }
            std::string name;
            std::string region;
            {
                InjuryConfig::GroupScope human(InjuryConfig::kHumanoid);
                const auto& h = GetBody();
                if (part >= h.partCount) {
                    return -1;
                }
                name = h.partName[part];
                region = h.regionName[h.partRegion[part]];
            }
            const auto& b = GetBody();
            for (int i = 0; i < b.partCount; ++i) {
                if (InjuryConfig::IEquals(b.partName[i], name)) {
                    return i;
                }
            }
            for (int i = 0; i < b.partCount; ++i) {
                if (InjuryConfig::IEquals(b.regionName[b.partRegion[i]], region)) {
                    return i;
                }
            }
            return -1;
        }

        bool IsHealing(const RE::EffectSetting* mgef, float magnitude)
        {
            using Flag = RE::EffectSetting::EffectSettingData::Flag;
            return mgef && magnitude > 0.0f &&
                   mgef->GetArchetype() == RE::EffectSetting::Archetype::kValueModifier &&
                   mgef->data.primaryAV == RE::ActorValue::kHealth && !mgef->IsDetrimental() &&
                   !mgef->data.flags.any(Flag::kRecover) &&
                   mgef->data.castingType != RE::MagicSystem::CastingType::kConstantEffect;
        }

        int SourceOf(RE::MagicItem* item)
        {
            if (!item) {
                return kSourceMagic;
            }
            using Type = RE::MagicSystem::SpellType;
            switch (item->GetSpellType()) {
            case Type::kSpell:
            case Type::kPower:
            case Type::kLesserPower:
            case Type::kVoicePower:
            case Type::kScroll:
                return kSourceSpell;
            case Type::kStaffEnchantment:
                return kSourceStaff;
            case Type::kPotion:
                return item->IsFood() ? kSourceFood : kSourcePotion;
            case Type::kIngredient:
                return kSourceFood;
            default:
                return kSourceMagic;
            }
        }

        // The sound potions are drunk with (vanilla ITMPotionUse): the most common consumption sound of the loaded
        // non-food potions. Food with it is a drink (mead, ale, wine, milk), any other food is eaten.
        const RE::BGSSoundDescriptorForm* DrinkSound()
        {
            static const RE::BGSSoundDescriptorForm* sound = [] {
                std::unordered_map<const RE::BGSSoundDescriptorForm*, int> counts;
                if (auto* data = RE::TESDataHandler::GetSingleton()) {
                    for (const auto* potion : data->GetFormArray<RE::AlchemyItem>()) {
                        if (potion && potion->data.consumptionSound && !potion->IsFood() && !potion->IsPoison()) {
                            ++counts[potion->data.consumptionSound];
                        }
                    }
                }
                const RE::BGSSoundDescriptorForm* best = nullptr;
                int most = 0;
                for (const auto& [s, n] : counts) {
                    if (n > most) {
                        best = s;
                        most = n;
                    }
                }
                SKSE::log::info("drink sound {:08X} ({} potions)", best ? best->GetFormID() : 0, most);
                return best;
            }();
            return sound;
        }

        // heal_feed key of the actor's race when it is a feeding beast form (session.json heal_feed.races: werewolf,
        // werebear), else empty. The races are looked up once (forms are loaded before any effect lands).
        std::string FeedRace(RE::Actor* actor)
        {
            static const std::vector<std::pair<RE::FormID, std::string>> races = [] {
                std::vector<std::pair<RE::FormID, std::string>> list;
                auto* data = RE::TESDataHandler::GetSingleton();
                for (const auto& r : InjuryConfig::FeedRaces()) {
                    auto* race = data ? data->LookupForm<RE::TESRace>(r.id, r.file) : nullptr;
                    if (race) {
                        list.emplace_back(race->GetFormID(), r.key);
                        SKSE::log::info("feed race {} {:08X} ({}:{:06X})", r.key, race->GetFormID(), r.file, r.id);
                    } else {
                        SKSE::log::warn("feed race {} not found ({}:{:06X}), feeding there is a plain heal", r.key, r.file, r.id);
                    }
                }
                return list;
            }();
            const auto* race = actor ? actor->GetRace() : nullptr;
            if (!race) {
                return {};
            }
            for (const auto& [id, key] : races) {
                if (race->GetFormID() == id) {
                    return key;
                }
            }
            return {};
        }

        // A healing source touched an actor: refresh its session, or start one (queuing kHealStart). An unhurt actor
        // (st null or no points) still gets the start line: healing feels nice anyway.
        // Food and ingredients: the eater healed themself, so the session has no caster (the line must not read as
        // someone else healing them).
        // feedKey: the actor is a beast form (werewolf, werebear) healing itself, i.e. feeding (kSourceFeed, no caster,
        // like food). hurt: health was below max before the effect; feeding at full health opens nothing (no line).
        void Seen(RE::FormID id, const State* st, RE::Actor* caster, RE::MagicItem* item, double now,
            const std::string& feedKey = {}, bool hurt = true)
        {
            const int source = feedKey.empty() ? SourceOf(item) : kSourceFeed;
            if (source == kSourceFood && item) {
                g_healFood[id] = item->GetFormID();
            }
            const int points = st ? TotalPoints(*st) : 0;
            if (source == kSourceFeed) {
                if (!hurt && points <= 0) {
                    SKSE::log::debug("feed at full health {:08X} item:{:08X}: no heal line", id, item ? item->GetFormID() : 0);
                    return;
                }
                g_healFeed[id] = feedKey;
            }
            if (const auto it = g_healers.find(id); it != g_healers.end()) {
                it->second.lastSeen = now;
                return;
            }
            if (points <= 0 && source != kSourceFeed) {
                // Unhurt: only a deliberate heal gets a line. A spell an actor casts on itself (not the player) is
                // ambient (regen abilities from other mods), and any unhurt start is limited to one per gap.
                const bool self = !caster || caster->GetFormID() == id;
                if (source != kSourceFood && self && id != 0x14) {
                    SKSE::log::debug("ambient self-heal skipped {:08X} item:{:08X} {}", id, item ? item->GetFormID() : 0,
                        item ? item->GetName() : "");
                    return;
                }
                if (const auto last = g_unhurtHealAt.find(id); last != g_unhurtHealAt.end() && now - last->second < kUnhurtHealGap) {
                    return;
                }
                g_unhurtHealAt[id] = now;
            }
            Healer healer;
            if (caster && source != kSourceFood && source != kSourceFeed) {
                healer.caster = caster->GetHandle();
            }
            healer.source = source;
            healer.startPoints = points;
            healer.lastSeen = now;
            g_healers[id] = healer;
            if (source != kSourceFood && source != kSourceFeed) {
                std::erase_if(g_healStart, [now](const auto& kv) { return now - kv.second.time > kHealStartKeep; });
                g_healStart[id] = { item ? item->GetFormID() : 0, points <= 0, now };
            }
            PushEvent(id, kHealStart, &healer, 0);
            SKSE::log::info("heal start {:08X} source:{} caster:{:08X} item:{:08X} {} points:{}", id, healer.source,
                caster ? caster->GetFormID() : 0, item ? item->GetFormID() : 0, item ? item->GetName() : "", points);
        }

        struct HealingEffect
        {
            RE::ActorHandle  caster;
            RE::MagicItem*   item = nullptr;
        };

        // Healing effects still running on the actor (concentration beams, heal over time). Game thread, g_lock NOT
        // held: effect ticks run with the effect list in use and wait for g_lock in the hooks, so holding g_lock
        // across VisitEffects deadlocks (game freeze). The caller hands the result to Seen under g_lock.
        std::vector<HealingEffect> CollectHealingEffects(RE::Actor* actor)
        {
            std::vector<HealingEffect> found;
            auto* target = actor->AsMagicTarget();
            if (!target) {
                return found;
            }
            // The engine's own walk: on VR GetActiveEffectList() is only a temporary snapshot.
            // VisitEffects, not VisitActiveEffects: with ENABLE_SKYRIM_VR the latter calls the SE-only REL::ID(33756),
            // which is an unrelated function on AE and crashes.
            struct Visitor : RE::MagicTarget::ForEachActiveEffectVisitor
            {
                std::vector<HealingEffect>& found;
                explicit Visitor(std::vector<HealingEffect>& a_found) : found(a_found) {}

                RE::BSContainer::ForEachResult Accept(RE::ActiveEffect* ae) override
                {
                    using Flag = RE::ActiveEffect::Flag;
                    // Effects being torn down (short-lived torture / quiet spells) can hold stale pointers.
                    if (!ae || !ae->effect || !ae->spell || ae->flags.any(Flag::kInactive, Flag::kDispelled)) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }
                    const auto* mgef = ae->GetBaseObject();
                    if (mgef && IsHealing(mgef, ae->magnitude)) {
                        found.push_back({ ae->caster, ae->spell });
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                }
            };
            SKSE::log::debug("scan effects {:08X}", actor->GetFormID());
            Visitor visitor(found);
            target->VisitEffects(visitor);
            return found;
        }

        // Health above the wounded level is healing: turn it into points on random parts (torture and real alike).
        // A healing source, or an actor without torture wounds, converts all of it; natural regen with torture wounds
        // only g_regenRate percent, the rest is taken back. Healing-source health left over (less than a point) stays
        // as g_healCredit: it converts at full value later and is never taken back, so healing costs what it does in
        // the base game.
        void ConvertHealth(RE::Actor* actor, RE::FormID id, State& st, double now, bool sourceActive)
        {
            auto* av = actor->AsActorValueOwner();
            const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
            if (maxHealth <= 0.0f) {
                return;
            }
            const float ratioT = RatioTorture(maxHealth);
            const float ratioR = RatioReal(maxHealth);
            const float excess = EffectiveHealth(actor, maxHealth) - WoundedLevel(st, maxHealth);
            if (excess <= 0.0f) {
                g_healCredit.erase(id);
                return;
            }
            const bool fullSpeed = sourceActive || !HasTorture(st);
            float budget = excess;
            float credit = 0.0f;
            float regen = 0.0f;
            if (!fullSpeed) {
                if (const auto it = g_healCredit.find(id); it != g_healCredit.end()) {
                    credit = std::min(it->second, excess);
                }
                regen = excess - credit;
                float& bank = g_regenBank[id];
                bank += regen * g_regenRate / 100.0f;
                budget = credit + bank;
            }
            float spent = 0.0f;
            while (true) {
                const bool torture = HasTorture(st);
                const bool real = RealTotal(st) > 0;
                if (!torture && !real) {
                    break;
                }
                // a coin between the open kinds; the other one when the pick costs more than what is left
                bool pickTorture = torture && (!real || RandomIndex(2) == 0);
                if (budget - spent < (pickTorture ? ratioT : ratioR) && (pickTorture ? real : torture)) {
                    pickTorture = !pickTorture;
                }
                const float cost = pickTorture ? ratioT : ratioR;
                if (budget - spent < cost) {
                    break;
                }
                if (pickTorture ? !HealTorturePoint(st, now) : !HealRealPoint(st)) {
                    break;
                }
                spent += cost;
            }
            if (spent > 0.0f) {
                SKSE::log::debug("convert {:08X} excess:{:.2f} budget:{:.2f} credit:{:.2f} spent:{:.2f} source:{} full_speed:{} points left:{}", id,
                    excess, budget, credit, spent, sourceActive, fullSpeed, TotalPoints(st));
            }
            if (fullSpeed) {
                if (sourceActive && budget - spent > 0.0f) {
                    g_healCredit[id] = budget - spent;
                } else {
                    g_healCredit.erase(id);
                }
                return;
            }
            // credit is spent first; only regen beyond it is taken back
            const float bankSpent = std::max(0.0f, spent - credit);
            if (const float left = credit - spent; left > 0.0f) {
                g_healCredit[id] = left;
            } else {
                g_healCredit.erase(id);
            }
            g_regenBank[id] = std::max(0.0f, budget - credit - bankSpent);
            if (const float extra = regen - bankSpent; extra > 0.0f) {
                ChangeHealth(actor, -extra);
            }
        }

        // Health for torture points just added, never below the floor (torture can't kill).
        void TakeHealth(RE::Actor* actor, int points)
        {
            auto* av = actor->AsActorValueOwner();
            const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
            const float health = EffectiveHealth(actor, maxHealth);
            const float floor = GetBody().floor * maxHealth;
            if (points <= 0 || maxHealth <= 0.0f || health <= floor) {
                SKSE::log::debug("take health {:08X} skipped: points:{} health:{:.1f} floor:{:.1f}", actor->GetFormID(), points, health, floor);
                return;
            }
            const float loss = std::min(points * RatioTorture(maxHealth), health - floor);
            SKSE::log::debug("take health {:08X} points:{} health:{:.1f} -> {:.1f} (max {:.1f}, floor {:.1f})", actor->GetFormID(), points,
                health, health - loss, maxHealth, floor);
            ChangeHealth(actor, -loss);
        }

        void NotifyPapyrus()
        {
            if (auto* source = SKSE::GetModCallbackEventSource()) {
                SKSE::ModCallbackEvent event{ "Injury_Engine_Injury", "", 0.0f, nullptr };
                source->SendEvent(&event);
            }
        }

        std::vector<std::int32_t> DrainPendingEvents()
        {
            std::vector<std::int32_t> codes;
            // an empty take must not wipe the arrays another Papyrus thread is still reading
            if (g_events.empty()) {
                return codes;
            }
            // A heal start waits kHealGroupWindow for its siblings (one cast, several targets); later events of the
            // same actor stay behind it.
            const double now = NowSeconds();
            std::vector<RE::FormID> blocked;
            std::vector<Event> held;
            std::vector<RE::FormID> actors;
            std::vector<RE::FormID> casters;
            for (const auto& e : g_events) {
                const bool wait = std::ranges::find(blocked, e.actor) != blocked.end() ||
                                  (e.kind == kHealStart && e.source != kSourceNone && now >= e.time && now - e.time < kHealGroupWindow);
                if (wait) {
                    blocked.push_back(e.actor);
                    held.push_back(e);
                    continue;
                }
                if (!RE::TESForm::LookupByID<RE::Actor>(e.actor)) {
                    continue;
                }
                const RE::FormID caster = IdOf(e.caster);
                SKSE::log::debug("sync event {:08X} kind:{} source:{} percent:{} caster:{:08X}", e.actor, e.kind, e.source, e.percent, caster);
                codes.push_back(e.kind * 10000 + e.source * 1000 + e.percent);
                actors.push_back(e.actor);
                casters.push_back(caster);
            }
            g_events = std::move(held);
            // an empty take must not wipe the arrays another Papyrus thread is still reading
            if (!codes.empty()) {
                g_syncActors = std::move(actors);
                g_syncCasters = std::move(casters);
            }
            return codes;
        }

        // ---- text --------------------------------------------------------------------------------------

        // Never a vague "someone": SkyrimNet followers read an unnamed victim as the player. Unnamed actors fall back
        // to their base name, then their race ("Wolf").
        std::string NameOf(RE::Actor* actor)
        {
            if (!actor) {
                return "an unknown attacker";
            }
            if (const char* name = actor->GetDisplayFullName(); name && *name) {
                return name;
            }
            if (const auto* base = actor->GetActorBase(); base && base->GetFullName() && *base->GetFullName()) {
                return base->GetFullName();
            }
            if (const auto* race = actor->GetRace(); race && race->GetFullName() && *race->GetFullName()) {
                return race->GetFullName();
            }
            return "an unknown person";
        }

        std::string LogActor(RE::Actor* actor)
        {
            if (!actor) {
                return "Someone (00000000)";
            }
            char buf[160];
            std::snprintf(buf, sizeof(buf), "%s (%08X)", NameOf(actor).c_str(), static_cast<std::uint32_t>(actor->GetFormID()));
            return buf;
        }

        const char* LogLevelName(int level)
        {
            switch (level) {
            case kLight:
                return "light";
            case kMedium:
                return "medium";
            case kSevere:
                return "severe";
            default:
                return "undamaged";
            }
        }

        std::string FormatHealthPercent(float health, float maxHealth)
        {
            if (maxHealth <= 0.0f) {
                return "0%";
            }
            const float pct = health / maxHealth * 100.0f;
            const float tenth = std::round(pct * 10.0f) / 10.0f;
            const float whole = std::round(tenth);
            if (std::fabs(tenth - whole) < 0.05f) {
                return std::format("{:.0f}%", whole);
            }
            return std::format("{:.1f}%", tenth);
        }

        void LogEvent(std::string_view category, const std::string& text)
        {
            if (text.empty()) {
                return;
            }
            if (auto logger = spdlog::get("event")) {
                logger->info("{}: {}", category, text);
            }
        }

        void LogInjuryPoint(std::string_view kind, RE::Actor* attacker, RE::Actor* victim, int source, int partIndex, int pointBefore,
            int pointAdded, int level, float amount, float healthAfter)
        {
            // One line per second per category + attacker + victim + source; the rest only count into skipped.
            int skipped = 0;
            {
                struct Throttle
                {
                    std::chrono::steady_clock::time_point last;
                    int skipped = 0;
                };
                static std::mutex throttleLock;
                static std::unordered_map<std::string, Throttle> throttles;
                const auto now = std::chrono::steady_clock::now();
                const std::string key = std::format("{}|{:08X}|{:08X}|{}", kind, attacker ? attacker->GetFormID() : 0u,
                    victim->GetFormID(), source);
                std::lock_guard lock(throttleLock);
                if (throttles.size() > 512) {
                    // drop keys idle for 10 s (their skipped counts are lost, as for a burst with no later line)
                    std::erase_if(throttles, [&](const auto& entry) { return now - entry.second.last > std::chrono::seconds(10); });
                }
                const auto it = throttles.find(key);
                if (it == throttles.end()) {
                    throttles[key] = { now, 0 };
                } else if (now - it->second.last < std::chrono::seconds(1)) {
                    ++it->second.skipped;
                    return;
                } else {
                    skipped = it->second.skipped;
                    it->second = { now, 0 };
                }
            }
            const auto* conf = InjuryConfig::Find(source);
            const auto& body = GetBody();
            const char* partName = partIndex >= 0 && partIndex < kMaxParts ? body.partName[partIndex].c_str() : "?";
            auto* av = victim->AsActorValueOwner();
            const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
            // `health` is the engine's value for this point; `actual` is the victim's live game health right now.
            LogEvent(kind, std::format("{} \xe2\x9e\xa4 {} | {} {} point:{}+{} level:{} amount:{:.1f} health:{} actual:{:.1f}/{:.1f} skipped:{}",
                LogActor(attacker), LogActor(victim), conf ? conf->id : "?", partName, pointBefore, pointAdded, LogLevelName(level),
                amount, FormatHealthPercent(healthAfter, maxHealth), av->GetActorValue(RE::ActorValue::kHealth), maxHealth, skipped));
        }

        std::string NarrationForm(int source, bool unarmed)
        {
            if (unarmed) {
                const std::string alt = InjuryConfig::Str(source, "narration.form_unarmed");
                if (!alt.empty()) {
                    return alt;
                }
            }
            return InjuryConfig::Str(source, "narration.form");
        }

        std::map<std::string, std::string> ActorVars(RE::Actor* actor)
        {
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            const bool female = base && base->IsFemale();
            return { { "name", NameOf(actor) },
                { "he", female ? "she" : "he" },
                { "him", female ? "her" : "him" },
                { "his", female ? "her" : "his" },
                { "reflexive", female ? "herself" : "himself" } };
        }

        // Narration and event text names actors, never "he" / "she": SkyrimNet followers attribute a bare pronoun to
        // the player. Pronoun placeholders (from mod JSON) render as the name. Looks / feels prompts keep ActorVars.
        std::map<std::string, std::string> NarrationVars(RE::Actor* actor)
        {
            const std::string name = NameOf(actor);
            return { { "name", name }, { "he", name }, { "him", name }, { "his", name + "'s" }, { "reflexive", name } };
        }

        const char* StageName(int source, int stage)
        {
            static const char* kFixed[] = { "light", "medium", "severe" };
            const auto* s = InjuryConfig::Find(source);
            if (s && stage >= 0 && stage < static_cast<int>(s->stages.size())) {
                return s->stages[stage].c_str();
            }
            return kFixed[std::clamp(stage, 0, 2)];
        }

        // "face", "back and left arm", "face, back and left arm" for a part bitmask.
        std::string PartsText(int source, int mask)
        {
            const std::string andWord = InjuryConfig::Str(source, "narration.list.and", " and ");
            const std::string comma = InjuryConfig::Str(source, "narration.list.comma", ", ");
            std::string text;
            int remaining = mask;
            for (int i = 0; i < kMaxParts && remaining != 0; ++i) {
                const int bit = 1 << i;
                if (!(remaining & bit)) {
                    continue;
                }
                remaining &= ~bit;
                const std::string& part = GetBody().partName[i];
                text += text.empty() ? part : (remaining == 0 ? andWord : comma) + part;
            }
            return text.empty() ? InjuryConfig::Str(source, "narration.list.fallback", "body") : text;
        }

        // Papyrus interns "start" / "end" as "Start" / "End"; fold before session.json lookups.
        std::string FoldPhase(std::string_view phase)
        {
            std::string ph(phase);
            std::ranges::transform(ph, ph.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ph;
        }

        // narration.hit.levels often lead with a redundant clause (", the small flame..."); scene start keeps the rest.
        std::string LevelSensationTail(std::string_view levelText)
        {
            const std::string text(levelText);
            const auto dot = text.find(". ");
            return dot != std::string::npos ? text.substr(dot + 2) : text;
        }

        // session.json wording, overridden per source by its narration.session.<key> (falling: "{target} hits {form}").
        std::string SceneStr(int source, const std::string& key, std::string_view fallback = {})
        {
            const std::string own = InjuryConfig::Str(source, "narration.session." + key);
            return own.empty() ? InjuryConfig::SessionStr(key, fallback) : own;
        }

        // One attacker, one victim. The words come from session.json (hit.* / clause / inline.*) and the
        // source's narration.form and narration.hit.levels. Short events and the scene's start / again line share this.
        std::string AttackLine(int source, RE::Actor* attacker, RE::Actor* victim, int mask, int level, bool again, bool unarmed,
            bool sceneStart = false)
        {
            InjuryConfig::GroupScope groupScope(GroupFor(victim));
            const std::string phase = again ? "again" : "start";
            auto vars = NarrationVars(victim);
            vars["target"] = NameOf(victim);
            vars["attackers"] = NameOf(attacker);
            vars["form"] = NarrationForm(source, unarmed);
            vars["parts"] = PartsText(source, mask);
            const std::string what = SceneStr(source, std::string("hit.") + phase,
                again ? "hits {target} again and again with {form}" : "hits {target} with {form}");
            vars["what"] = InjuryConfig::Render(what, vars);
            const std::string sentence = InjuryConfig::Render(SceneStr(source, "clause", "{attackers} {what}"), vars);
            const std::string feeling = InjuryConfig::Render(
                InjuryConfig::Str(source, "narration.hit.levels." + std::to_string(std::clamp(level, 0, 3))), NarrationVars(victim));
            const std::string tail = InjuryConfig::Render(
                InjuryConfig::SessionStr(std::string("inline.") + phase,
                    again ? ", the last one hitting {target}'s {parts}" : " hitting {target}'s {parts}"),
                vars);
            // scene start: name the part, drop the level text's lead clause and start its next sentence on its own
            if (sceneStart && !again && feeling.find(". ") != std::string::npos) {
                return sentence + tail + ". " + LevelSensationTail(feeling);
            }
            return sentence + tail + feeling;
        }

        // The source whose heal_events wording fits the actor: torture-only wounds use the torture type with the
        // most left (whipping when they are all healed), anything else generic's.
        int HealEventsSource(const State* st)
        {
            const int whip = WhipIndex();
            const int generic = InjuryConfig::GenericIndex();
            if (st && RealTotal(*st) == 0 && AnyTortureHit(*st)) {
                int best = -1;
                int most = 0;
                for (int s = 0; s < kMaxSources; ++s) {
                    if (const int left = SourceDeficit(*st, s); SourceHit(*st, s) && InjuryConfig::Find(s) && (best < 0 || left > most)) {
                        best = s;
                        most = left;
                    }
                }
                if (best >= 0 && (most > 0 || whip < 0)) {
                    return best;
                }
                if (whip >= 0) {
                    return whip;
                }
            }
            return generic >= 0 ? generic : whip;
        }

        // part: the aimed part (-1 = roll one). side: in, the side the attack started on (0 none); out, the side this
        // point used (pass it to the next point of the same attack so a spill keeps preferring that side).
        std::int32_t TortureHit(RE::Actor* actor, RE::Actor* attacker, State& st, int source, int part, double now, int& index, float amount,
            int* side = nullptr)
        {
            const auto& body = GetBody();
            const RE::FormID id = actor->GetFormID();
            const bool fresh = !HasOpenDamage(st);
            const int deficitBefore = Deficit(st);

            // Candidates: the parts this type reaches; full parts are skipped while any can still take a point
            // (a point there adds nothing).
            std::array<int, kMaxParts> candidates{};
            int count = 0;
            const bool female = IsFemale(actor);
            const auto* conf = InjuryConfig::Find(source);
            const std::array<float, kMaxParts>* weight = nullptr;
            const auto reach = SourceReach(source, female, weight);
            for (int i = 0; i < ActiveParts(); ++i) {
                if (reach[i] && !PartFullTorture(st, i)) {
                    candidates[count++] = i;
                }
            }
            if (count == 0) {
                for (int i = 0; i < ActiveParts(); ++i) {
                    if (reach[i]) {
                        candidates[count++] = i;
                    }
                }
            }
            // A requested part the actor can't take (sexual parts off, other sex) falls back to random.
            const bool wanted = part >= 0 && part < ActiveParts() && PartFits(female, part);
            if (body.hasGraph) {
                // With a part graph the attack is aimed at any part the type reaches (full or not); a full one spills
                // to its nearest open neighbour, so its share stays near where it was aimed.
                int aimed = part;
                if (!wanted) {
                    std::array<int, kMaxParts> all{};
                    int n = 0;
                    for (int i = 0; i < ActiveParts(); ++i) {
                        if (reach[i]) {
                            all[n++] = i;
                        }
                    }
                    aimed = n > 0 ? WeightedPart(all, n, *weight) : -1;
                }
                const int useSide = SideOf(aimed, side ? *side : 0);
                index = aimed;
                // full, or a part this type does not reach (a whip that struck the face): the nearest open part it reaches
                if (aimed >= 0 && (PartFullTorture(st, aimed) || !reach[aimed])) {
                    std::array<bool, kMaxParts> open{};
                    for (int k = 0; k < count; ++k) {
                        open[candidates[k]] = !PartFullTorture(st, candidates[k]);
                    }
                    const int to = NearestOpen(aimed, useSide, open, nullptr, *weight);
                    if (to >= 0) {
                        SKSE::log::debug("spill {:08X} {}: {} full -> {} (dist {}, {})", id, conf ? conf->id : "?", body.partName[aimed],
                            body.partName[to], body.dist[aimed][to],
                            body.within[to] == aimed ? "subpart" : useSide != 0 && body.side[to] == useSide ? "same side" : "any");
                        index = to;
                    } else if (!wanted) {
                        index = WeightedPart(candidates, count, *weight);  // nothing linked is open: the old random pick
                    }
                }
                if (index < 0) {
                    index = WeightedPart(candidates, count, *weight);
                }
                if (side) {
                    *side = useSide;
                }
            } else {
                index = wanted ? part : WeightedPart(candidates, count, *weight);
            }

            const int top = PartTorture(st, index);
            // The part's state before the hit (any torture type): 0 undamaged .. 3 severe.
            const int level = TortureStage(top, index) + 1;
            Cell& c = st.torture[source][index];
            const int pointBefore = c.hit ? c.deficit : 0;
            if (top <= 0) {
                st.lastHours[index] = now;
            }
            c.hit = true;
            c.deficit = std::min(body.partMax[index], std::max(0, c.deficit) + 1);
            g_lastTorture[id][source] = NowRealSeconds();
            // A hit ends the victim's heal session (no event: Papyrus closes its side on the hit).
            g_healers.erase(id);
            TakeHealth(actor, Deficit(st) - deficitBefore);
            const int pointAdded = c.deficit - pointBefore;
            const float healthAfter = actor->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth) + PendingHealth(id);
            LogInjuryPoint("torture", attacker, actor, source, index, pointBefore, pointAdded, level, amount, healthAfter);
            SKSE::log::debug("hit {:08X} {} part:{} level:{} types:{} fresh:{} deficit:{} -> {}", id, conf ? conf->id : "?",
                body.partName[index], level, CellsText(st, index), fresh, deficitBefore, Deficit(st));
            return EncodeHit(fresh, source, 1 << index, level);
        }
    }

    void LogLine(std::string_view kind, std::string_view narrationType, std::string_view sessionType, std::string_view text)
    {
        if (text.empty()) {
            return;
        }
        if (auto logger = spdlog::get("event")) {
            logger->info("{}:{}:{} {}", kind, narrationType, sessionType, text);
        }
    }

    bool IsInternalDamage()
    {
        return g_internal > 0;
    }

    void RestoreHealth(RE::Actor* actor, float amount)
    {
        if (!actor || amount <= 0.0f || actor->IsDead()) {
            return;
        }
        InternalScope scope;
        actor->AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, amount);
    }

    void NoteUncaused(RE::Actor* victim, float amount, int source, float healthAfter)
    {
        if (!victim || amount <= 0.0f || source < 0 || victim->IsDead()) {
            return;
        }
        {
            std::lock_guard lock(g_lock);
            if (g_uncaused.size() > 512) {
                g_uncaused.clear();
            }
            auto [it, inserted] = g_uncaused.try_emplace(victim->GetFormID());
            if (inserted) {
                it->second = { source, 0.0f, healthAfter + amount, NowRealSeconds() };
            }
            it->second.sum += amount;
        }
        SKSE::log::debug("uncaused {:08X} {} amount:{:.1f} held", victim->GetFormID(), SourceId(source), amount);
        NotifyPapyrus();  // starts the sync loop that resolves it
    }

    namespace
    {
        // Held uncaused damage older than kUncausedHold: the health that did not come back lands as one hit when it
        // reaches injury_engine.body.uncaused_min_percent of max health; the rest is dropped (damage-then-restore
        // scripts: bathing, animation ends). The game already took the health, so the share torture absorbs is
        // given back.
        void ResolveUncaused()
        {
            struct Due
            {
                RE::FormID id;
                Uncaused u;
            };
            std::vector<Due> due;
            float minPercent = 0.0f;
            {
                std::lock_guard lock(g_lock);
                const double now = NowRealSeconds();
                for (auto it = g_uncaused.begin(); it != g_uncaused.end();) {
                    if (now - it->second.first >= kUncausedHold) {
                        due.push_back({ it->first, it->second });
                        it = g_uncaused.erase(it);
                    } else {
                        ++it;
                    }
                }
                minPercent = g_uncausedMinPercent;
            }
            for (const auto& [id, u] : due) {
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
                if (!actor || actor->IsDead()) {
                    continue;
                }
                auto* av = actor->AsActorValueOwner();
                const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
                const float health = av->GetActorValue(RE::ActorValue::kHealth);
                // health missing above the current max is no wound (a max-health shrink after the hold started)
                const float stuck = std::clamp(std::min(u.top, maxHealth) - health, 0.0f, u.sum);
                const float threshold = maxHealth * minPercent / 100.0f;
                // a buff ending around the held damage (its mark may come just after the damage call) took that health
                const bool buff = Classifier::RecentBuffChange(actor, kUncausedHold + 1.0);
                const bool land = !buff && maxHealth > 0.0f && stuck > 0.0f && stuck >= threshold;
                SKSE::log::info("uncaused {} {} sum:{:.1f} stuck:{:.1f} threshold:{:.1f} -> {}", LogActor(actor), SourceId(u.source), u.sum, stuck,
                    threshold, land ? "landed" : buff ? "dropped (buff change)" : "dropped");
                if (land) {
                    const float pass = OnDamage(actor, nullptr, stuck, u.source, false);
                    RestoreHealth(actor, stuck - pass);
                }
            }
        }
    }

    namespace
    {
        constexpr double kPrecisionLashAge = 0.5;  // a lash comes this long at most after its weapon hit

        std::int32_t HitPoints(RE::Actor* actor, RE::Actor* attacker, std::string_view sourceId, int part, bool configPoints)
        {
            const int source = InjuryConfig::IndexOf(sourceId);
            if (!actor || actor->IsDead() || !InjuryConfig::IsTorture(source)) {
                return -1;
            }
            InjuryConfig::GroupScope groupScope(GroupFor(actor));
            if (InjuryConfig::IsDisabled(source)) {
                SKSE::log::debug("hit {:08X} {}: disabled for group {}, ignored", actor->GetFormID(), sourceId,
                    InjuryConfig::GroupName(InjuryConfig::CurrentGroup()));
                return -1;
            }
            part = TranslatePart(part);
            if (part < 0 && configPoints) {
                // Hit() from a whip lash: the padded whip's weapon hit (ProcessHitData) came just before the ENCH /
                // HitFrame lash; Precision's struck part (this victim's group index) aims it
                part = PrecisionBridge::TakePart(actor, attacker, kPrecisionLashAge);
            }
            HealthBatch batch;  // applied after the unlock (declared first, destroyed last)
            std::lock_guard lock(g_lock);
            const double now = NowHours();
            State* existing = Current(actor, now);
            State& st = Track(actor, existing);
            int index = -1;
            int side = 0;
            const std::int32_t code = TortureHit(actor, attacker, st, source, part, now, index, 0.0f, &side);
            // hook.points_per_hit: the rest of the points land on the part the first one picked (spilling once full)
            const auto* conf = InjuryConfig::Find(source);
            for (int p = 1; configPoints && conf && p < conf->pointsPerHit; ++p) {
                TortureHit(actor, attacker, st, source, index, now, index, 0.0f, &side);
            }
            return code;
        }
    }

    std::int32_t Hit(RE::Actor* actor, RE::Actor* attacker, std::string_view sourceId)
    {
        return HitPoints(actor, attacker, sourceId, -1, true);
    }

    std::int32_t HitPart(RE::Actor* actor, RE::Actor* attacker, std::string_view sourceId, int part)
    {
        return HitPoints(actor, attacker, sourceId, part, false);
    }

    std::int32_t RealHit(RE::Actor* actor, RE::Actor* attacker, std::string_view base, int points, bool narrate)
    {
        const int source = InjuryConfig::IndexOf(base, false);
        if (!actor || actor->IsDead() || source < 0 || points < 1) {
            return -1;
        }
        auto* av = actor->AsActorValueOwner();
        const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
        if (maxHealth <= 0.0f) {
            return -1;
        }
        // the same path as hooked damage: points worth of health, torture wounds absorb their share first
        const float amount = points * RatioReal(maxHealth);
        const float pass = OnDamage(actor, attacker, amount, source, false, false, false, narrate);
        SKSE::log::debug("real hit {:08X} {} points:{} amount:{:.1f} pass:{:.1f} narrate:{}", actor->GetFormID(), InjuryConfig::Find(source)->id, points,
            amount, pass, narrate);
        if (pass > 0.0f) {
            InternalScope scope;
            av->DamageActorValue(RE::ActorValue::kHealth, pass);
        }
        return source;
    }

    namespace
    {
        // Hooked torture damage (out-of-combat punches, "Torture" spells): the game applies none
        // of it. A melee hit is hook.points_per_hit points on one part; spell damage lands hook.points_per_second
        // points per real second whatever the spell's own damage.
        float OnTortureDamage(RE::Actor* victim, RE::Actor* attacker, float amount, const InjuryConfig::Source& conf, int source,
            bool physicalMelee, int preferredPart)
        {
            auto* av = victim->AsActorValueOwner();
            const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
            if (maxHealth <= 0.0f) {
                return amount;
            }
            {
                HealthBatch batch;  // health lands after the unlock, still before this returns to the hook
                std::lock_guard lock(g_lock);
                const RE::FormID id = victim->GetFormID();
                const TortureBatchKey batchKey{ id, attacker ? attacker->GetFormID() : 0, source };
                const double nowReal = NowRealSeconds();
                bool newBatch = true;
                double elapsed = 0.0;
                if (const auto batchIt = g_tortureBatchLast.find(batchKey); batchIt != g_tortureBatchLast.end()) {
                    elapsed = nowReal - batchIt->second;
                    newBatch = elapsed > kTortureBatchGap;
                }
                g_tortureBatchLast[batchKey] = nowReal;
                if (g_tortureBatchLast.size() > 512) {
                    g_tortureBatchLast.clear();
                    g_tortureBatchLast[batchKey] = nowReal;
                }

                int hits = 1;
                if (!physicalMelee) {
                    float& carry = g_tortureCarry[id][source];
                    if (newBatch) {
                        // The first tick of a beam always lands one wound so narration can start.
                        carry = 0.0f;
                        hits = 1;
                    } else {
                        carry += static_cast<float>(std::min(elapsed, 0.5)) * conf.pointsPerSecond;
                        hits = std::min(static_cast<int>(carry), 8);
                        carry -= static_cast<float>(hits);
                        if (hits == 0) {
                            return 0.0f;
                        }
                    }
                }
                const double now = NowHours();
                State* existing = Current(victim, now);
                State& st = Track(victim, existing);
                int mask = 0;
                int level = 0;
                int lastPart = -1;
                bool fresh = false;
                for (int i = 0; i < hits; ++i) {
                    int index = -1;
                    int side = 0;
                    // a Precision body part aims every point of the hit (a full part spills to the nearest open one)
                    std::int32_t code = TortureHit(victim, attacker, st, source, preferredPart, now, index, amount, &side);
                    if (i == 0) {
                        fresh = code >= 100000000;
                    }
                    // a melee hit is several points on the same part (spilling once full)
                    for (int p = 1; physicalMelee && p < conf.pointsPerHit; ++p) {
                        const std::int32_t more = TortureHit(victim, attacker, st, source, index, now, index, amount, &side);
                        level = std::max(level, static_cast<int>(more % 10));
                    }
                    lastPart = index;
                    mask |= 1 << index;
                    level = std::max(level, static_cast<int>(code % 10));
                }
                {
                    HitEntry e;
                    e.victim = id;
                    if (attacker) {
                        e.attacker = attacker->GetHandle();
                    }
                    e.source = source;
                    e.mask = mask;
                    e.level = level;
                    e.fresh = fresh;
                    e.unarmed = false;
                    e.count = hits;
                    PushHit(e);
                }
            }
            NotifyPapyrus();
            return 0.0f;
        }
    }

    float OnDamage(RE::Actor* victim, RE::Actor* attacker, float amount, int source, bool physicalMelee, bool unarmedForm, bool applied,
        bool narrate, int preferredPart)
    {
        if (!victim || amount <= 0.0f || !InjuryConfig::Find(source) || victim->IsDead()) {
            return amount;
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        const auto* conf = InjuryConfig::Find(source);
        if (InjuryConfig::IsDisabled(source) || conf->unreachable) {
            // disabled torture on this group: ignored (no wound, no health lost); a health source the group has no
            // part for (drowning without lungs) or one it disables: the game's damage passes through untracked
            SKSE::log::debug("damage {:08X} {}: {} for group {}, {}", victim->GetFormID(), conf->id,
                conf->unreachable ? "no part" : "disabled", InjuryConfig::GroupName(InjuryConfig::CurrentGroup()),
                conf->IsTorture() ? "ignored" : "passed through");
            return conf->IsTorture() ? 0.0f : amount;
        }
        if (conf->IsTorture()) {
            return OnTortureDamage(victim, attacker, amount, *conf, source, physicalMelee, preferredPart);
        }
        if (conf->model != "health") {
            return amount;
        }
        auto* av = victim->AsActorValueOwner();
        const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
        if (maxHealth <= 0.0f) {
            return amount;
        }
        // Already at or below zero before this hit (dying, IsDead not set yet): hits keep landing for a moment. Not a
        // wound, and it must not take the killing blow (g_lastReal) from the hit that brought health below zero.
        if (const float before = av->GetActorValue(RE::ActorValue::kHealth) + (applied ? amount : 0.0f); before <= 0.0f) {
            SKSE::log::debug("damage {:08X} {}: victim already at {:.1f} health, ignored", victim->GetFormID(), conf->id, before);
            return amount;
        }
        float pass = amount;
        bool notify = false;  // only when Papyrus has something to do: a hit, a new tracked actor, torture replaced, a heal dropped
        {
            std::lock_guard lock(g_lock);
            const double now = NowHours();
            const RE::FormID id = victim->GetFormID();
            State* existing = Current(victim, now);
            State& st = Track(victim, existing);
            const bool fresh = !HasOpenDamage(st);
            const bool female = IsFemale(victim);
            const float ratioT = RatioTorture(maxHealth);
            const float ratioR = RatioReal(maxHealth);
            if (!existing) {
                // an unwounded actor: earlier small hits still count while their health is missing. Missing health is
                // what the Health damage modifier holds (regen and healing lower it), not max - current: a temporary
                // Health buff can put health above the permanent max. HandleHealthDamage runs after the damage, so this
                // hit is in the modifier already; on a path that runs before it this only undercounts.
                if (const auto it = g_realCarry.find(id); it != g_realCarry.end()) {
                    const float missing = -victim->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kDamage, RE::ActorValue::kHealth) - amount;
                    st.carry = std::clamp(missing, 0.0f, it->second);
                    SKSE::log::debug("damage {:08X} {}: carry {:.2f} from the last hit, {:.2f} still missing -> {:.2f}", id, conf->id, it->second,
                        missing, st.carry);
                    g_realCarry.erase(it);
                }
            }

            // One attack lands on one part (tortured parts first). Torture points there hold health down: the
            // attack replaces them first (health is not lowered by that part; the part's maximum drops and the
            // other types are clamped to it) and their health becomes real points on the same part. The attack
            // stays on that part until it is full, then moves to another one. Full: the part holds as large a share
            // of its real max as the body has lost health after this hit (RealCaps).
            const float missing = MissingPercent(victim, maxHealth, applied ? 0.0f : amount);
            const auto caps = RealCaps(missing);
            const bool canReplaceFirst = amount >= ratioT - 1e-3f;
            int part = -1;
            if (preferredPart >= 0 && preferredPart < GetBody().partCount) {
                // the struck part (Precision): used while it can take this attack, else (full, or a part this source
                // does not reach) the graph spill from it
                const bool open = conf->partWeight[preferredPart] > 0.0f && PartActive(preferredPart, female) &&
                                  ((canReplaceFirst && TortureOpen(st, preferredPart)) || !PartFullReal(st, preferredPart, caps));
                part = open ? preferredPart
                            : SpillPart(st, female, conf->partWeight, canReplaceFirst, caps, preferredPart, SideOf(preferredPart, 0), id, conf->id);
            } else {
                part = PickPart(st, female, conf->partWeight, canReplaceFirst, caps);
            }
            const int firstPart = part;
            // a spill prefers the side the attack started on (the struck part's, else the first part's)
            const int attackSide = SideOf(preferredPart >= 0 && preferredPart < GetBody().partCount ? preferredPart : firstPart, 0);
            if (firstPart < 0) {
                SKSE::log::debug("health {:08X} {}: no part can take a point (amount:{:.1f} missing:{:.1f}%)", id, conf->id, amount, missing);
            }
            int lastPart = firstPart;
            float left = amount;
            float absorbed = 0.0f;
            int replacedNow = 0;
            int points = 0;
            int mask = 0;
            int level = 0;
            int narrateMask = 0;  // parts at minor or worse after their point: only those are narrated
            std::vector<HealthLogEntry> healthLogs;
            // Each round replaces a torture point or fills carry, so a real hit ends within ~2 rounds per point the
            // body holds. If a round ever stops making progress the game freezes (no crash log): stop and log instead.
            int rounds = 0;
            while (left > 1e-4f && part >= 0) {
                if (++rounds > 1000) {
                    SKSE::log::error("damage {:08X} {}: part loop stopped after {} rounds (part:{} left:{:.4f} carry:{:.4f})", id, conf->id,
                        rounds - 1, part, left, st.carry);
                    part = -1;  // drop the rest like a body with every part full
                    break;
                }
                if (TortureOpen(st, part) && left >= ratioT - 1e-3f) {
                    ReplaceTorturePoint(st, part);
                    left -= ratioT;
                    absorbed += ratioT;
                    st.carry += ratioT;
                    ++replacedNow;
                } else if (!PartFullReal(st, part, caps)) {
                    const float take = std::min(left, std::max(0.0f, ratioR - st.carry));
                    left -= take;
                    st.carry += take;
                } else {
                    part = SpillPart(st, female, conf->partWeight, left >= ratioT - 1e-3f, caps, part, attackSide, id, conf->id);
                    continue;
                }
                while (st.carry >= ratioR - 1e-4f) {
                    if (PartFullReal(st, part, caps)) {
                        // a real point needs room below the cap
                        part = SpillPart(st, female, conf->partWeight, false, caps, part, attackSide, id, conf->id);
                        if (part < 0) {
                            break;
                        }
                    }
                    st.carry -= ratioR;
                    // the part's real stage before the point lands: 0 none / below minor .. 3 severe
                    const int pointLevel = RealStage(RealOnPart(st, part), part) + 1;
                    const int countBefore = st.real[source][part];
                    ++st.real[source][part];
                    if (RealStage(RealOnPart(st, part), part) >= 0) {
                        narrateMask |= 1 << part;
                        level = std::max(level, pointLevel);
                    }
                    healthLogs.push_back({ part, countBefore, pointLevel });
                    lastPart = part;
                    mask |= 1 << part;
                    ++points;
                }
            }
            if (part < 0) {
                // every part is full: the rest is dropped
                st.carry = std::min(st.carry, ratioR);
            }
            st.carry = std::max(st.carry, 0.0f);
            absorbed = std::min(absorbed, amount);
            pass = amount - absorbed;
            ClearTortureIfDone(st);
            const char* firstName = firstPart >= 0 ? GetBody().partName[firstPart].c_str() : "none";

            if (!narrate && narrateMask != 0) {
                SKSE::log::debug("damage {:08X} {}: silent (caller narrates), no hit queued", id, conf->id);
                narrateMask = 0;
            }
            notify = g_healers.erase(id) > 0 || replacedNow > 0 || narrateMask != 0;  // real damage ends the heal session too (silently)
            if (g_lastReal.size() > 512) {
                g_lastReal.clear();
            }
            g_lastReal[id] = { attacker ? attacker->GetHandle() : RE::ActorHandle{}, source, lastPart, unarmedForm, NowSeconds() };
            if (mask == 0) {
                SKSE::log::debug("damage {:08X} {} part:{} amount:{:.1f} absorbed:{:.1f} torture_replaced:{}: no new point (carry {:.2f})", id,
                    conf->id, firstName, amount, absorbed, replacedNow, st.carry);
            }
            if (mask != 0 && narrateMask == 0 && narrate) {
                SKSE::log::debug("damage {:08X} {}: parts {} below minor, not narrated", id, conf->id, PartsText(source, mask));
            }
            if (mask != 0) {
                if (narrateMask != 0) {
                    HitEntry e;
                    e.victim = id;
                    if (attacker) {
                        e.attacker = attacker->GetHandle();
                    }
                    e.source = source;
                    e.mask = narrateMask;
                    e.level = level;
                    e.fresh = fresh;
                    e.unarmed = unarmedForm;
                    PushHit(e);
                }
                const float currentHealth = av->GetActorValue(RE::ActorValue::kHealth);
                const float finalHealth = currentHealth - pass;
                for (std::size_t i = 0; i < healthLogs.size(); ++i) {
                    const auto& entry = healthLogs[i];
                    const float healthAfter = i + 1 == healthLogs.size() ? finalHealth : currentHealth - ratioR * static_cast<float>(i + 1);
                    LogInjuryPoint("health", attacker, victim, source, entry.part, entry.countBefore, 1, entry.level, ratioR, healthAfter);
                }
                SKSE::log::info("health: {} -> {} | {} total:{:.1f} points:{} parts:{} level:{} health:{:.1f}->{:.1f}/{:.1f}",
                    LogActor(attacker), LogActor(victim), conf->id, amount, points, PartsText(source, mask), LogLevelName(level), currentHealth,
                    finalHealth, maxHealth);
                if (replacedNow > 0 && firstPart >= 0) {
                    SKSE::log::debug("damage {:08X} {} types after replacement: {}", id, firstName, CellsText(st, firstPart));
                }
            }
            if (!AnyInjury(st)) {
                const float carry = st.carry;
                Erase(id);  // also lets a torture-downed actor stand up (ReleaseDowned)
                if (carry > 0.0f) {
                    if (g_realCarry.size() > 512) {
                        g_realCarry.clear();
                    }
                    g_realCarry[id] = carry;
                    SKSE::log::debug("damage {:08X} {}: carry {:.2f} kept for the next hit", id, conf->id, carry);
                }
            } else if (!existing) {
                notify = true;  // a newly tracked actor: the sync loop must start
            }
        }
        if (notify) {
            NotifyPapyrus();
        }
        return pass;
    }

    std::int32_t HealPart(RE::Actor* actor, int part, float health)
    {
        if (!actor || actor->IsDead() || health <= 0.0f) {
            return -1;
        }
        auto* av = actor->AsActorValueOwner();
        const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
        if (maxHealth <= 0.0f) {
            return -1;
        }
        int healedPoints = 0;
        {
            InjuryConfig::GroupScope groupScope(GroupFor(actor));
            part = TranslatePart(part);
            HealthBatch batch;
            std::lock_guard lock(g_lock);
            const double now = NowHours();
            const RE::FormID id = actor->GetFormID();
            State* st = Current(actor, now);
            if (!st) {
                return 0;
            }
            const int points = std::max(1, static_cast<int>(std::floor(health / RatioTorture(maxHealth) + 1e-3f)));
            for (int i = 0; i < points; ++i) {
                if (!HealTorturePoint(*st, now, part) && !(part >= 0 && HealTorturePoint(*st, now, -1))) {
                    break;
                }
                ++healedPoints;
            }
            ClearTortureIfDone(*st);
            if (healedPoints > 0) {
                // Raise health with the wounded level so SyncHealth sees no excess to convert again.
                ChangeHealth(actor, healedPoints * RatioTorture(maxHealth));
            }
            SKSE::log::info("heal part {:08X} part:{} health:{:.1f} points:{}", id, part, health, healedPoints);
        }
        if (healedPoints > 0) {
            NotifyPapyrus();
        }
        return healedPoints;
    }

    int PartIndex(std::string_view name)
    {
        if (name.empty()) {
            return -1;
        }
        const auto& b = GetBody();
        for (int i = 0; i < b.partCount; ++i) {
            if (InjuryConfig::IEquals(b.partName[i], name)) {
                return i;
            }
        }
        // Regions: the first part in that region ("head" -> face).
        for (int i = 0; i < b.partCount; ++i) {
            const int region = b.partRegion[i];
            if (region >= 0 && region < static_cast<int>(b.regionName.size()) && InjuryConfig::IEquals(b.regionName[region], name)) {
                return i;
            }
        }
        return -1;
    }

    bool HasOpenWounds(RE::Actor* actor)
    {
        if (!actor) {
            return false;
        }
        InjuryConfig::GroupScope groupScope;
        std::lock_guard lock(g_lock);
        const State* st = Current(actor, NowHours());
        return st && HasOpenDamage(*st);
    }

    bool IsHealing(RE::Actor* actor)
    {
        if (!actor) {
            return false;
        }
        std::lock_guard lock(g_lock);
        return ActiveHealer(actor->GetFormID(), NowSeconds()) != nullptr;
    }

    std::vector<std::int32_t> TakeHits()
    {
        std::lock_guard lock(g_lock);
        std::vector<std::int32_t> codes;
        // an empty take must not wipe the arrays another Papyrus thread is still reading
        if (g_hits.empty()) {
            return codes;
        }
        const auto now = std::chrono::steady_clock::now();
        const auto keyOf = [](const HitEntry& e) {
            return std::format("{:08X}|{:08X}|{}", e.victim, e.attacker.native_handle(), e.source);
        };
        // One hit per victim, attacker and source per kHitGap; the rest wait (merged) in g_hits.
        std::vector<bool> release(g_hits.size(), false);
        bool any = false;
        for (std::size_t i = 0; i < g_hits.size(); ++i) {
            const auto it = g_hitReleased.find(keyOf(g_hits[i]));
            if (it == g_hitReleased.end() || now - it->second >= kHitGap) {
                release[i] = true;
                any = true;
            }
        }
        if (!any) {
            return codes;
        }
        // Real damage clears the victim's torture scene: do not hold that victim's other hits behind it.
        for (std::size_t i = 0; i < g_hits.size(); ++i) {
            const auto* conf = InjuryConfig::Find(g_hits[i].source);
            if (release[i] && conf && !conf->IsTorture()) {
                for (std::size_t j = 0; j < g_hits.size(); ++j) {
                    if (g_hits[j].victim == g_hits[i].victim) {
                        release[j] = true;
                    }
                }
            }
        }
        // filled locally: if every released hit is dropped (victim gone) the last batch's arrays stay as they were
        std::vector<RE::FormID> victims;
        std::vector<RE::FormID> attackers;
        std::vector<bool> unarmed;
        std::vector<int> counts;
        std::vector<HitEntry> held;
        for (std::size_t i = 0; i < g_hits.size(); ++i) {
            const auto& e = g_hits[i];
            if (!release[i]) {
                held.push_back(e);
                continue;
            }
            g_hitReleased[keyOf(e)] = now;
            auto* victim = RE::TESForm::LookupByID<RE::Actor>(e.victim);
            if (!victim) {
                SKSE::log::debug("take hits: victim {:08X} gone, hit dropped", e.victim);
                continue;
            }
            SKSE::log::debug("take hits: {:08X} {} mask:{} level:{} fresh:{} count:{}", e.victim, SourceId(e.source), e.mask, e.level,
                e.fresh, e.count);
            codes.push_back(EncodeHit(e.fresh, e.source, e.mask, e.level));
            victims.push_back(e.victim);
            attackers.push_back(IdOf(e.attacker));
            unarmed.push_back(e.unarmed);
            counts.push_back(e.count);
        }
        g_hits = std::move(held);
        if (!codes.empty()) {
            g_hitVictims = std::move(victims);
            g_hitAttackers = std::move(attackers);
            g_hitUnarmed = std::move(unarmed);
            g_hitCounts = std::move(counts);
        }
        for (auto it = g_hitReleased.begin(); it != g_hitReleased.end();) {
            it = now - it->second > std::chrono::seconds(10) ? g_hitReleased.erase(it) : std::next(it);
        }
        return codes;
    }

    void QueueHit(RE::Actor* victim, RE::Actor* attacker, std::int32_t code)
    {
        if (!victim || code < 0) {
            return;
        }
        HitEntry e;
        e.victim = victim->GetFormID();
        if (attacker) {
            e.attacker = attacker->GetHandle();
        }
        e.level = code % 10;
        e.mask = (code / 10) % 100000;
        e.source = (code / 1000000) % 100;
        e.fresh = code >= 100000000;
        std::lock_guard lock(g_lock);
        PushHit(e);
    }

    int HitCount(std::size_t index)
    {
        std::lock_guard lock(g_lock);
        return index < g_hitCounts.size() ? g_hitCounts[index] : 1;
    }

    bool HitUnarmed(std::size_t index)
    {
        std::lock_guard lock(g_lock);
        return index < g_hitUnarmed.size() && g_hitUnarmed[index];
    }

    std::vector<RE::Actor*> HitVictims()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_hitVictims);
    }

    std::vector<RE::Actor*> HitAttackers()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_hitAttackers);
    }

    void NoteHealingSource(RE::Actor* target, RE::TESObjectREFR* caster, RE::MagicItem* item, RE::Effect* effect, bool hurt)
    {
        if (!target || !effect || !IsHealing(effect->baseEffect, effect->effectItem.magnitude)) {
            return;
        }
        if (target->IsDead()) {
            return;
        }
        bool notify = false;
        {
            std::lock_guard lock(g_lock);
            const RE::FormID id = target->GetFormID();
            const auto it = g_actors.find(id);
            SKSE::log::debug("healing effect on {:08X} item:{:08X} caster:{:08X} magnitude:{:.1f} tracked:{}", id, item ? item->GetFormID() : 0,
                caster ? caster->GetFormID() : 0, effect->effectItem.magnitude, it != g_actors.end());
            const bool hadHealer = g_healers.contains(id);
            const std::size_t events = g_events.size();
            // a beast form healing itself (no caster or its own cast) is feeding: vanilla Feed() casts FeedBoost on the player
            auto* casterActor = caster ? caster->As<RE::Actor>() : nullptr;
            const std::string feedKey = !casterActor || casterActor == target ? FeedRace(target) : std::string{};
            Seen(id, it != g_actors.end() ? &it->second : nullptr, casterActor, item, NowSeconds(), feedKey, hurt);
            // a refresh of an open session or a skipped ambient self-heal needs no Papyrus thread
            notify = g_events.size() != events || (!hadHealer && g_healers.contains(id));
        }
        // Outside g_lock: other plugins' mod event sinks run inside SendEvent.
        if (notify) {
            NotifyPapyrus();
        }
    }

    std::vector<std::int32_t> TakeSyncEvents()
    {
        std::lock_guard lock(g_lock);
        return DrainPendingEvents();
    }

    namespace
    {
        // Torture at or below body.bleedout_below of max health puts the actor into bleedout (once a second it is put
        // back down if the AI stood it up: `recheck`); health above it lets the actor get up. Caller holds g_lock.
        void UpdateBleedout(RE::Actor* actor, RE::FormID id, const State& st, bool recheck)
        {
            const bool downed = g_downed.contains(id);
            if (actor->IsDead() || actor->IsDisabled() || actor->IsDeleted()) {
                return;
            }
            auto* av = actor->AsActorValueOwner();
            const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
            const float health = av->GetActorValue(RE::ActorValue::kHealth) + PendingHealth(id);
            const float threshold = GetBody().bleedoutBelow * maxHealth;
            // A SexLab / OStim scene owns the actor: let go (stand it up only if still bleeding out, so it can walk
            // to its position; a scene animation that already replaced the bleedout idle is left alone) and do not
            // put it down while the scene lasts. After the scene the rule below applies again.
            if (InAnimationScene(actor)) {
                if (downed) {
                    g_collapsePending.erase(id);
                    g_downed.erase(id);
                    SendBleedout(id, false, true);
                    SKSE::log::info("downed {} taken by an animation scene: released", LogActor(actor));
                }
                return;
            }
            if (!downed) {
                if (g_bleedoutEnabled.load() && GetBody().bleedout && maxHealth > 0.0f && HasTorture(st) && health <= threshold) {
                    g_downed.insert(id);
                    g_collapsePending.insert(id);
                    SendBleedout(id, true);
                    SKSE::log::info("downed {} at {:.1f}/{:.1f}: bleedout", LogActor(actor), health, maxHealth);
                }
                return;
            }
            if (!g_bleedoutEnabled.load() || !GetBody().bleedout || health > threshold || !HasTorture(st)) {
                // Real damage that replaced the last torture can leave health at zero: that bleedout is the game's own
                // (an essential actor), so drop ours without standing the actor up.
                if (health <= 0.0f) {
                    g_collapsePending.erase(id);
                    g_downed.erase(id);
                    SKSE::log::info("downed {} handed to the game's bleedout at {:.1f}/{:.1f}", LogActor(actor), health, maxHealth);
                    return;
                }
                ReleaseDowned(id);
                SKSE::log::info("downed {} recovered at {:.1f}/{:.1f} (torture:{})", LogActor(actor), health, maxHealth, HasTorture(st));
                Classifier::OnStoodUp(actor);
                return;
            }
            if (spdlog::should_log(spdlog::level::debug)) {
                const auto tick = std::chrono::steady_clock::now();
                auto [logIt, first] = g_downedLog.try_emplace(id, tick);
                if (first || tick - logIt->second >= std::chrono::seconds(10)) {
                    logIt->second = tick;
                    SKSE::log::debug("downed {} held: health {:.1f}/{:.1f} line:{:.1f} wounded:{:.1f} torture:{} real:{}", LogActor(actor), health,
                        maxHealth, threshold, WoundedLevel(st, maxHealth), Deficit(st), RealTotal(st));
                }
            }
            if (recheck) {
                SendBleedout(id, true, true);
            }
        }
    }

    bool IsDowned(RE::Actor* actor)
    {
        if (!actor) {
            return false;
        }
        {
            std::lock_guard lock(g_lock);
            if (g_downed.contains(actor->GetFormID())) {
                return true;
            }
        }
        // The game's own bleedout sets both the life state (kBleedout / kEssentialDown) and the graph bool
        // IsBleedingOut. Either one alone is stale: Diary of Mine stands captured slaves up with PlayIdle(BleedOutStop),
        // which leaves the life state at bleedout (saved with the game), and refused panel starts on standing victims.
        const bool lifeDown = actor->IsBleedingOut();
        bool graphDown = false;
        const bool graphRead = actor->GetGraphVariableBool("IsBleedingOut", graphDown);
        graphDown = graphRead && graphDown;
        if (lifeDown && graphDown) {
            return true;
        }
        if ((lifeDown || graphDown) && spdlog::should_log(spdlog::level::debug)) {
            static std::mutex s_logLock;
            static std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> s_staleLog;
            const auto tick = std::chrono::steady_clock::now();
            std::lock_guard logLock(s_logLock);
            auto [it, first] = s_staleLog.try_emplace(actor->GetFormID(), tick);
            if (first || tick - it->second >= std::chrono::seconds(10)) {
                it->second = tick;
                auto* av = actor->AsActorValueOwner();
                const float health = av ? av->GetActorValue(RE::ActorValue::kHealth) : 0.0f;
                const float maxHealth = av ? av->GetPermanentActorValue(RE::ActorValue::kHealth) : 0.0f;
                SKSE::log::debug("IsDowned {}: life state {} graph IsBleedingOut {}{} health {:.1f}/{:.1f}, not down", LogActor(actor),
                    static_cast<int>(actor->AsActorState()->GetLifeState()), graphDown, graphRead ? "" : " (unread)", health, maxHealth);
            }
        }
        return false;
    }

    float TortureProgress(RE::Actor* actor)
    {
        if (!actor || actor->IsDead()) {
            return 0.0f;
        }
        InjuryConfig::GroupScope scope(GroupFor(actor));  // GroupFor takes g_lock itself
        std::lock_guard lock(g_lock);
        const auto it = g_actors.find(actor->GetFormID());
        if (it == g_actors.end() || !HasTorture(it->second)) {
            return 0.0f;
        }
        auto* av = actor->AsActorValueOwner();
        const float maxHealth = av->GetPermanentActorValue(RE::ActorValue::kHealth);
        if (maxHealth <= 0.0f) {
            return 0.0f;
        }
        // the same health the torture bleedout reads (UpdateBleedout): full = 0, the collapse line = 1
        const float health = av->GetActorValue(RE::ActorValue::kHealth) + PendingHealth(actor->GetFormID());
        const float span = 1.0f - GetBody().bleedoutBelow;
        if (span <= 0.0f) {
            return 0.0f;
        }
        return std::clamp((1.0f - health / maxHealth) / span, 0.0f, 1.0f);
    }

    void SetTortureBleedout(bool enabled)
    {
        g_bleedoutEnabled.store(enabled);
        if (!enabled) {
            std::lock_guard lock(g_lock);
            for (const auto id : std::vector<RE::FormID>(g_downed.begin(), g_downed.end())) {
                ReleaseDowned(id);
            }
        }
    }

    std::vector<std::int32_t> SyncHealth()
    {
        ResolveUncaused();
        InjuryConfig::GroupScope groupScope;  // Current sets each actor's group
        HealthBatch batch;  // take-backs land after the unlock (declared first, destroyed last)
        std::lock_guard lock(g_lock);
        const double nowHours = NowHours();
        const double now = NowSeconds();
        std::vector<RE::FormID> ids;
        ids.reserve(g_actors.size());
        for (const auto& [id, st] : g_actors) {
            ids.push_back(id);
        }
        for (const auto id : ids) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                Erase(id);
                continue;
            }
            if (!actor->Is3DLoaded()) {
                // Unloaded: no health to sync, but game time still heals torture. Healed or dead entries are dropped
                // silently (nobody sees it), so the co-save and TrackedCount do not keep them.
                const auto found = g_actors.find(id);
                if (actor->IsDead()) {
                    SKSE::log::info("forget {:08X} (dead while unloaded)", id);
                    Erase(id);
                } else if (found != g_actors.end()) {
                    Advance(found->second, nowHours);
                    ClearTortureIfDone(found->second);
                    if (!AnyInjury(found->second)) {
                        SKSE::log::info("forget {:08X} (healed while unloaded)", id);
                        Erase(id);
                    }
                }
                continue;
            }
            State* st = Current(actor, nowHours);
            if (!st) {
                continue;
            }
            bool scanQueued = false;
            if (!actor->IsDead() && !actor->IsDisabled() && !actor->IsDeleted()) {
                const auto tick = std::chrono::steady_clock::now();
                auto& last = g_lastScan[id];
                if (tick - last >= std::chrono::seconds(1)) {
                    last = tick;
                    scanQueued = true;
                    SKSE::GetTaskInterface()->AddTask([id]() {
                        auto* a = RE::TESForm::LookupByID<RE::Actor>(id);
                        if (!a || a->IsDead() || a->IsDisabled() || a->IsDeleted() || !a->Is3DLoaded()) {
                            return;
                        }
                        const auto effects = CollectHealingEffects(a);  // without g_lock (see there)
                        if (effects.empty()) {
                            return;
                        }
                        std::lock_guard taskLock(g_lock);
                        const auto found = g_actors.find(id);
                        if (found == g_actors.end()) {
                            return;
                        }
                        const double now = NowSeconds();
                        for (const auto& e : effects) {
                            auto caster = e.caster.get();
                            Seen(id, &found->second, caster.get(), e.item, now);
                        }
                    });
                }
            }
            const Healer* healer = ActiveHealer(id, now);
            ConvertHealth(actor, id, *st, nowHours, healer != nullptr);
            if (!actor->IsDead()) {
                FitRealToHealth(actor, *st);
            }
            ClearTortureIfDone(*st);
            UpdateBleedout(actor, id, *st, scanQueued);

            // No kPainGone: after ClearTortureIfDone "no open damage" and "no injury" are the same state, so it was
            // always followed by kFullyHealed in the same pass.
            if (!AnyInjury(*st)) {
                SKSE::log::info("forget {:08X} (healed)", id);
                PushEvent(id, kFullyHealed, healer, 100);
                Erase(id);
                continue;
            }
            if (g_healEventSource.size() > 512) {
                g_healEventSource.clear();
            }
            g_healEventSource[id] = HealEventsSource(st);
            // A scan queued this pass may refresh lastSeen on the game thread; do not stop the session yet.
            if (const auto it = g_healers.find(id); it != g_healers.end() && !healer && !scanQueued) {
                const int percent = Percent(it->second, TotalPoints(*st));
                SKSE::log::info("heal stopped {:08X} {}%", id, percent);
                PushEvent(id, kHealStopped, &it->second, percent);
                g_healers.erase(it);
            }
        }
        // Heal sessions on unhurt (untracked) actors end silently once the source is gone.
        for (auto it = g_healers.begin(); it != g_healers.end();) {
            it = !g_actors.contains(it->first) && now - it->second.lastSeen >= kSourceLinger ? g_healers.erase(it) : std::next(it);
        }

        return DrainPendingEvents();
    }

    std::vector<RE::Actor*> SyncActors()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_syncActors);
    }

    std::vector<RE::Actor*> SyncCasters()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_syncCasters);
    }

    RE::FormID HealItem(RE::Actor* actor)
    {
        if (!actor) {
            return 0;
        }
        std::lock_guard lock(g_lock);
        const auto it = g_healStart.find(actor->GetFormID());
        return it != g_healStart.end() ? it->second.item : 0;
    }

    int TrackedCount()
    {
        std::lock_guard lock(g_lock);
        // Only loaded actors keep the sync loop running: SyncHealth skips the others (they heal by game time on their
        // next access). The load sink (InitDeaths) restarts the loop when one comes back.
        std::size_t loaded = 0;
        for (const auto& [id, st] : g_actors) {
            if (const auto* actor = RE::TESForm::LookupByID<RE::Actor>(id); actor && actor->Is3DLoaded()) {
                ++loaded;
            }
        }
        return static_cast<int>(loaded + g_events.size() + g_hits.size() + g_uncaused.size());
    }

    std::string PartName(int part)
    {
        if (part < 0 || part >= GetBody().partCount) {
            return {};
        }
        return GetBody().partName[part];
    }

    std::string PartNameFor(RE::Actor* actor, int part)
    {
        InjuryConfig::GroupScope groupScope(GroupFor(actor));
        return PartName(part);
    }

    int PartForNode(RE::Actor* victim, const RE::NiAVObject* node, bool fromBehind, std::string* matched)
    {
        if (!victim || !node) {
            return -1;
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        const auto& body = GetBody();
        const bool female = IsFemale(victim);
        const int facing = fromBehind ? 2 : 1;
        const auto lists = [&](int part, std::string_view name) {
            for (const auto& prefix : body.nodes[part]) {
                if (name.size() >= prefix.size() && _strnicmp(name.data(), prefix.c_str(), prefix.size()) == 0) {
                    return true;
                }
            }
            return false;
        };
        // a few levels up: some hit bodies sit on helper nodes under the bone a part lists
        int depth = 0;
        for (const RE::NiAVObject* at = node; at && depth < 8; at = at->parent, ++depth) {
            const std::string_view name = at->name.c_str() ? at->name.c_str() : "";
            if (name.empty()) {
                continue;
            }
            std::array<int, kMaxParts> found{};
            int count = 0;
            for (int i = 0; i < ActiveParts(); ++i) {
                if (PartFits(female, i) && (body.facing[i] == 0 || body.facing[i] == facing) && lists(i, name)) {
                    found[count++] = i;
                }
            }
            if (count == 0) {
                continue;
            }
            if (matched) {
                *matched = std::string(name);
            }
            // small parts (share below 1) roll first, in body order; then the first part that always takes its bone
            for (int k = 0; k < count; ++k) {
                const int i = found[k];
                if (body.nodeShare[i] < 1.0f && body.nodeShare[i] > 0.0f && RandomFloat(0.0f, 1.0f) < body.nodeShare[i]) {
                    return i;
                }
            }
            for (int k = 0; k < count; ++k) {
                if (body.nodeShare[found[k]] >= 1.0f) {
                    return found[k];
                }
            }
            // only small parts list this node and none rolled: keep looking up (the core part on the parent bone)
        }
        return -1;
    }

    std::string SourceId(int source)
    {
        const auto* s = InjuryConfig::Find(source);
        return s ? s->id : std::string{};
    }

    int SourceCount()
    {
        return InjuryConfig::SourceCount();
    }

    std::string StateJson(RE::Actor* actor)
    {
        nlohmann::json out = { { "sources", nlohmann::json::array() } };
        if (!actor) {
            return InjuryConfig::Dump(out);
        }
        InjuryConfig::GroupScope groupScope;
        std::lock_guard lock(g_lock);
        const State* st = Current(actor, NowHours());
        if (st) {
            const auto& body = GetBody();
            auto vars = ActorVars(actor);
            // Torture feelings: text.feels.torture.<region>.<stage>, or during a heal session text.feels.heal.<region>.<level>.
            const bool healing = ActiveHealer(actor->GetFormID(), NowSeconds()) != nullptr;
            for (int s = 0; s < InjuryConfig::SourceCount(); ++s) {
                const auto* conf = InjuryConfig::Find(s);
                const bool torture = conf->IsTorture();
                nlohmann::json parts = nlohmann::json::array();
                for (int i = 0; i < body.partCount; ++i) {
                    if (i >= ActiveParts() && i != body.lungs) {
                        continue;
                    }
                    const int stage = torture ? TortureStage(st->torture[s][i].deficit, i) : RealStage(st->real[s][i], i);
                    if (stage < 0) {
                        continue;
                    }
                    const std::string& region = body.regionName[body.partRegion[i]];
                    vars["part"] = body.partName[i];
                    const std::string key = region + "." + std::to_string(stage);
                    const std::string feels = !torture ? "text.feels." : healing ? "text.feels.heal." : "text.feels.torture.";
                    parts.push_back({ { "part", body.partName[i] }, { "region", region },
                        { "stage", torture && healing ? kHealLevels[stage] : StageName(s, stage) },
                        { "look", InjuryConfig::Render(InjuryConfig::Str(s, "text.looks." + key), vars) },
                        { "feel", InjuryConfig::Render(InjuryConfig::Str(s, feels + key), vars) } });
                }
                if (parts.empty()) {
                    continue;
                }
                out["sources"].push_back({ { "id", conf->id },
                    { "looks_heading", InjuryConfig::Str(s, "text.looks_heading") },
                    { "feels_intro", InjuryConfig::Render(InjuryConfig::Str(s, "text.feels_intro"), vars) },
                    { "feels_outro", InjuryConfig::Str(s, "text.feels_outro") },
                    { "parts", parts } });
            }
        }
        // Nothing shown: say so outright, so the LLM drops wounds still in the dialogue history (session.json "healed").
        if (out["sources"].empty() && !actor->IsDead()) {
            out["healed"] = InjuryConfig::Render(InjuryConfig::SessionStr("healed", "{name} is completely healed."), NarrationVars(actor));
        }
        return InjuryConfig::Dump(out);
    }

    std::string OverlayJson()
    {
        const int whip = WhipIndex();
        InjuryConfig::GroupScope human(InjuryConfig::kHumanoid);  // the defaults: humanoid's body
        const auto& humanBody = GetBody();
        nlohmann::json partMax = nlohmann::json::array();
        for (int i = 0, n = ActiveParts(); i < n; ++i) {
            partMax.push_back(humanBody.partMax[humanBody.overlayOrder[i]]);
        }
        // Bar colors per torture type: its overlay_colors (light / medium / severe), whipping's overlay.colors.
        nlohmann::json sourceColors = nlohmann::json::object();
        for (int s = 0; s < InjuryConfig::SourceCount(); ++s) {
            if (!InjuryConfig::IsTorture(s)) {
                continue;
            }
            nlohmann::json colors = InjuryConfig::Json(s, "overlay_colors");
            if (!colors.is_object()) {
                colors = InjuryConfig::Json(s, "overlay.colors");
            }
            if (colors.is_object()) {
                sourceColors[InjuryConfig::Find(s)->id] = colors;
            }
        }
        nlohmann::json out = { { "title", InjuryConfig::Str(whip, "overlay.title", "Torture Damage") },
            { "max", CapacityTorture() }, { "part_max", partMax }, { "medium", humanBody.medium }, { "severe", humanBody.severe },
            { "colors", whip >= 0 ? InjuryConfig::Json(whip, "overlay.colors") : nlohmann::json::object() },
            { "source_colors", sourceColors }, { "actors", nlohmann::json::array() } };
        std::lock_guard lock(g_lock);
        InjuryConfig::GroupScope groupScope;
        for (const auto& [id, st] : g_actors) {
            if (!AnyTortureHit(st)) {
                continue;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || !actor->Is3DLoaded() || actor->IsDead()) {
                continue;
            }
            // Each actor's bar uses its own group's body: its active parts in its overlay order.
            InjuryConfig::SetGroup(st.group);
            const auto& body = GetBody();
            const int active = ActiveParts();
            nlohmann::json actorPartMax = nlohmann::json::array();
            for (int i = 0; i < active; ++i) {
                actorPartMax.push_back(body.partMax[body.overlayOrder[i]]);
            }
            // The bar shows the latest torture type alone: its points per part, out of the parts it reaches.
            // No open type (healed or replaced away): empty parts, the page retires the bar.
            const int source = OverlaySource(st, id);
            nlohmann::json parts = nlohmann::json::array();
            int max = 0;
            if (source >= 0) {
                const std::array<float, kMaxParts>* weight = nullptr;
                const auto reach = SourceReach(source, IsFemale(actor), weight);
                for (int i = 0; i < active; ++i) {
                    const int part = body.overlayOrder[i];
                    parts.push_back(reach[part] ? st.torture[source][part].deficit : 0);
                    max += reach[part] ? body.partMax[part] : 0;
                }
            } else {
                for (int i = 0; i < active; ++i) {
                    parts.push_back(0);
                }
            }
            const bool healing = ActiveHealer(id, NowSeconds()) != nullptr;
            // All the actor's real damage, not only what replaced torture: a real point is 1% of max health, so
            // `real` is the share of max health real wounds take (0..1); the page draws it as the red segment.
            const double real = std::min(RealTotal(st), 100) / 100.0;
            out["actors"].push_back({ { "id", id }, { "name", NameOf(actor) },
                { "source", source >= 0 ? InjuryConfig::Find(source)->id : std::string() }, { "max", max > 0 ? max : CapacityTorture() },
                { "replaced", st.replaced }, { "real", real }, { "healing", healing }, { "parts", parts },
                { "part_max", actorPartMax } });
        }
        return InjuryConfig::Dump(out);
    }

    std::string PartPointsJson(RE::Actor* actor)
    {
        if (!actor) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(actor));
        const auto& body = GetBody();
        const bool female = IsFemale(actor);
        std::lock_guard lock(g_lock);
        const State* st = Current(actor, NowHours());
        nlohmann::json parts = nlohmann::json::array();
        for (int i = 0; i < body.partCount; ++i) {
            if (!PartFits(female, i) || i == body.lungs) {  // torture points only: never on the lungs
                continue;
            }
            parts.push_back({ { "name", body.partName[i] }, { "points", st ? PartTorture(*st, i) : 0 },
                { "max", body.partMax[i] } });
        }
        const nlohmann::json out = { { "total", st ? Deficit(*st) : 0 }, { "max", CapacityTorture() }, { "parts", parts } };
        return InjuryConfig::Dump(out);
    }

    std::string HitText(std::string_view sourceId, RE::Actor* attacker, RE::Actor* victim, int mask, int level, int count, bool noCause,
        bool unarmedForm)
    {
        const int source = InjuryConfig::IndexOf(sourceId);
        if (source < 0 || !victim) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        const std::string levelText = LevelText(sourceId, victim, level);
        const std::string parts = PartsText(source, mask);
        if (!noCause && attacker && attacker != victim) {
            return AttackLine(source, attacker, victim, mask, level, count > 1, unarmedForm);
        }
        auto vars = NarrationVars(victim);
        // an attacker's hit returned AttackLine above: only "no cause" or "by nobody" is left
        const std::string by = noCause ? std::string() : InjuryConfig::Str(source, "narration.hit.by_none");
        std::string times;
        if (count == 2) {
            times = InjuryConfig::Str(source, "narration.hit.times.two");
        } else if (count > 4) {
            times = InjuryConfig::Str(source, "narration.hit.times.many");
        } else if (count > 1) {
            times = InjuryConfig::Str(source, "narration.hit.times.several");
        }
        auto lead = vars;
        lead["parts"] = parts;
        lead["verb"] = InjuryConfig::Str(source, std::popcount(static_cast<unsigned>(mask)) > 1 ? "narration.hit.verb_many" : "narration.hit.verb_one");
        lead["times"] = times;
        lead["by"] = by;
        const std::string text = InjuryConfig::Render(InjuryConfig::Str(source, "narration.hit.lead"), lead);
        return text + levelText;
    }

    std::string LevelText(std::string_view sourceId, RE::Actor* victim, int level)
    {
        const int source = InjuryConfig::IndexOf(sourceId);
        if (source < 0 || !victim) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        return InjuryConfig::Render(
            InjuryConfig::Str(source, "narration.hit.levels." + std::to_string(std::clamp(level, 0, 3))), NarrationVars(victim));
    }

    std::string DeathText(int source, RE::Actor* attacker, RE::Actor* victim, int part, bool unarmedForm)
    {
        if (!victim || !InjuryConfig::Find(source)) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        const auto& body = GetBody();
        if (part < 0 || part >= body.partCount) {
            part = RandomIndex(body.coreCount);
        }
        // death text exists for the main regions and the lungs: a sexual part dies as the nearest one (lips: head,
        // else body)
        std::string region = "body";
        if (!body.IsSexual(part)) {
            region = body.regionName[body.partRegion[part]];
        } else if (body.partName[part] == "lips") {
            region = "head";
        }
        const nlohmann::json lines = InjuryConfig::Json(source, "death.regions." + region);
        if (!lines.is_array() || lines.empty() || !lines[0].is_string()) {
            return {};
        }
        auto vars = NarrationVars(victim);
        vars["part"] = body.partName[part];
        vars["form"] = NarrationForm(source, unarmedForm);
        const bool named = attacker && attacker != victim;
        vars["attacker"] = NameOf(attacker);
        std::string text = InjuryConfig::Render(InjuryConfig::Str(source, named ? "death.lead" : "death.lead_none"), vars);
        const auto& pick = lines[RandomIndex(static_cast<int>(lines.size()))];
        text += InjuryConfig::Render(pick.is_string() ? pick.get<std::string>() : std::string(), vars);
        const nlohmann::json soil = InjuryConfig::Json(source, "death.soil");
        const float weight = InjuryConfig::Number(source, "death.soil_scale", 0.0f);
        const float chance = SoilChance(weight);
        SKSE::log::debug("death soil chance {:.2f} (humanoid {:.0f}%, weight {:.2f})", chance, g_soilChance.load(), weight);
        if (soil.is_array() && !soil.empty() && chance > 0.0f && RandomFloat(0.0f, 1.0f) < chance) {
            const auto& extra = soil[RandomIndex(static_cast<int>(soil.size()))];
            if (extra.is_string()) {
                text += " " + InjuryConfig::Render(extra.get<std::string>(), vars);
            }
        }
        return text;
    }

    std::string DeathText(std::string_view sourceId, RE::Actor* attacker, RE::Actor* victim, int part)
    {
        return DeathText(InjuryConfig::IndexOf(sourceId), attacker, victim, part, false);
    }

    namespace
    {
        // A death within kDeathWindow of the victim's last real hit: that hit was the killing blow. TESDeathEvent
        // comes twice (dying, then dead); the first one takes the record, so it is narrated once.
        class DeathSink : public RE::BSTEventSink<RE::TESDeathEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* event, RE::BSTEventSource<RE::TESDeathEvent>*) override
            {
                auto* victim = event && event->actorDying ? event->actorDying->As<RE::Actor>() : nullptr;
                if (!victim) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                LastReal rec;
                {
                    std::lock_guard lock(g_lock);
                    // torture must never kill: say so even without verbose logging
                    if (const auto st = g_actors.find(victim->GetFormID()); !event->dead && st != g_actors.end() && HasTorture(st->second)) {
                        const auto last = g_lastReal.find(victim->GetFormID());
                        auto* killer = event->actorKiller ? event->actorKiller->As<RE::Actor>() : nullptr;
                        SKSE::log::info("death {} under torture, killer {}, last real hit: {}", LogActor(victim), LogActor(killer),
                            last != g_lastReal.end() ? std::format("{} {:.1f}s ago", SourceId(last->second.source), NowSeconds() - last->second.when)
                                                     : std::string("none"));
                    }
                    const auto it = g_lastReal.find(victim->GetFormID());
                    if (it == g_lastReal.end()) {
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    rec = it->second;
                    g_lastReal.erase(it);
                }
                const double age = NowSeconds() - rec.when;
                const auto* conf = InjuryConfig::Find(rec.source);
                if (age > kDeathWindow || !conf || conf->IsTorture()) {
                    SKSE::log::debug("death {:08X}: last real hit {:.1f}s old, no killing blow", victim->GetFormID(), age);
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto attackerPtr = rec.attacker.get();  // keeps the attacker alive while the text is built
                RE::Actor* attacker = attackerPtr.get();
                if (!attacker && event->actorKiller) {
                    attacker = event->actorKiller->As<RE::Actor>();
                }
                std::string text = DeathText(rec.source, attacker, victim, rec.part, rec.unarmed);
                InjuryConfig::GroupScope groupScope(GroupFor(victim));
                SKSE::log::info("death {} by {} ({}): {} part:{} text:{}", LogActor(victim), LogActor(attacker),
                    InjuryConfig::GroupName(InjuryConfig::CurrentGroup()), conf->id,
                    rec.part >= 0 && rec.part < kMaxParts ? GetBody().partName[rec.part] : "none", text.empty() ? "(none)" : "yes");
                if (text.empty()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                {
                    std::lock_guard lock(g_lock);
                    if (g_deaths.size() < 64) {
                        g_deaths.push_back({ victim->GetHandle(), attacker ? attacker->GetHandle() : RE::ActorHandle{}, rec.source,
                            std::move(text) });
                    }
                }
                NotifyPapyrus();
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // A tracked (wounded) actor's 3D loads again: restart the sync loop, which stops while only unloaded actors
        // are tracked (TrackedCount).
        class LoadSink : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
            {
                if (!event || !event->loaded) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                bool tracked = false;
                {
                    std::lock_guard lock(g_lock);
                    tracked = g_actors.contains(event->formID);
                }
                if (tracked) {
                    SKSE::log::debug("tracked actor {:08X} loaded, sync restarts", event->formID);
                    NotifyPapyrus();
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void InitDeaths()
    {
        static DeathSink sink;
        static LoadSink loadSink;
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESDeathEvent>(&sink);
            holder->AddEventSink<RE::TESObjectLoadedEvent>(&loadSink);
            SKSE::log::info("InjuryEngine: death and object load event sinks registered");
        }
    }

    void InitSceneFactions()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }
        g_sexLabFaction = data->LookupForm<RE::TESFaction>(0xE50F, "SexLab.esm");
        g_ostimFaction = data->LookupForm<RE::TESFaction>(0xECA, "OStim.esp");
        SKSE::log::info("InjuryEngine: scene factions SexLab:{} OStim:{}", g_sexLabFaction ? "found" : "missing",
            g_ostimFaction ? "found" : "missing");
    }

    std::vector<std::string> TakeDeaths()
    {
        std::lock_guard lock(g_lock);
        std::vector<std::string> texts;
        // an empty take must not wipe the arrays another Papyrus thread is still reading
        if (g_deaths.empty()) {
            return texts;
        }
        g_deathVictims.clear();
        g_deathAttackers.clear();
        g_deathSources.clear();
        for (auto& d : g_deaths) {
            const RE::FormID victim = IdOf(d.victim);
            if (!victim) {
                continue;
            }
            texts.push_back(d.text);
            g_deathVictims.push_back(victim);
            g_deathAttackers.push_back(IdOf(d.attacker));
            g_deathSources.push_back(SourceId(d.source));
        }
        g_deaths.clear();
        return texts;
    }

    std::vector<RE::Actor*> DeathVictims()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_deathVictims);
    }

    std::vector<RE::Actor*> DeathAttackers()
    {
        std::lock_guard lock(g_lock);
        return ResolveActors(g_deathAttackers);
    }

    std::vector<std::string> DeathSources()
    {
        std::lock_guard lock(g_lock);
        return g_deathSources;
    }

    std::string HealMapText(RE::Actor* victim)
    {
        if (!victim) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(victim));
        // (source, level) -> parts at that heal level, in first-seen part order.
        struct Group
        {
            int source, level, mask;
        };
        std::vector<Group> groups;
        {
            std::lock_guard lock(g_lock);
            const auto it = g_actors.find(victim->GetFormID());
            if (it == g_actors.end()) {
                return {};
            }
            const State& st = it->second;
            for (int i = 0; i < ActiveParts(); ++i) {
                int top = -1;
                int points = 0;
                for (int s = 0; s < kMaxSources; ++s) {
                    if (const Cell& c = st.torture[s][i]; c.hit && c.deficit > points) {
                        top = s;
                        points = c.deficit;
                    }
                }
                if (top < 0) {
                    continue;
                }
                const int level = TortureStage(points, i);
                auto g = std::ranges::find_if(groups, [&](const Group& x) { return x.source == top && x.level == level; });
                if (g == groups.end()) {
                    groups.push_back({ top, level, 1 << i });
                } else {
                    g->mask |= 1 << i;
                }
            }
        }
        auto vars = NarrationVars(victim);
        std::string text;
        for (const auto& g : groups) {
            vars["parts"] = PartsText(g.source, g.mask);
            const std::string sentence =
                InjuryConfig::Render(InjuryConfig::Str(g.source, std::string("narration.heal.level.") + kHealLevels[g.level]), vars);
            if (!sentence.empty()) {
                text += (text.empty() ? "" : " ") + sentence;
            }
        }
        return text;
    }

    std::string SourceHealText(int kind, int healingSource, int percent, RE::Actor* caster, RE::Actor* target)
    {
        if (!target) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(target));
        int conf;
        bool unhurt;
        RE::FormID foodId = 0;
        std::string feedKey;
        bool realOnly = false;  // real wounds and no torture: the heal map says nothing, so the feed line adds heal_feed.wounds
        {
            std::lock_guard lock(g_lock);
            const auto it = g_actors.find(target->GetFormID());
            conf = HealEventsSource(it != g_actors.end() ? &it->second : nullptr);
            // fully healed: the State is gone, so word it after the wounds the actor had at the last sync
            if (const auto last = g_healEventSource.find(target->GetFormID());
                kind == kFullyHealed && it == g_actors.end() && last != g_healEventSource.end() && InjuryConfig::Find(last->second)) {
                conf = last->second;
            }
            unhurt = it == g_actors.end() || TotalPoints(it->second) <= 0;
            if (const auto f = g_healFood.find(target->GetFormID()); f != g_healFood.end()) {
                foodId = f->second;
            }
            if (const auto f = g_healFeed.find(target->GetFormID()); f != g_healFeed.end()) {
                feedKey = f->second;
            }
            realOnly = it != g_actors.end() && RealTotal(it->second) > 0 && Deficit(it->second) <= 0;
        }
        auto vars = NarrationVars(target);
        const std::string name = vars["name"];
        // Food: the eater healed themself. "Amy eats the Apple Pie and feels better."; no stopped line (no light fades).
        // Feeding (werewolf, werebear): "As a werewolf, Bob's fangs tear into ..."; Papyrus follows it with the heal map.
        // Afterwards it reads like food: no caster, no stopped line, the .none wording.
        const bool feed = healingSource == kSourceFeed;
        if (feed && kind == kHealStart) {
            std::string text = InjuryConfig::Render(
                InjuryConfig::SessionStr("heal_feed." + (feedKey.empty() ? std::string("werewolf") : feedKey)), vars);
            if (realOnly) {
                const std::string wounds = InjuryConfig::Render(InjuryConfig::SessionStr("heal_feed.wounds"), vars);
                if (!wounds.empty()) {
                    text += (text.empty() ? "" : " ") + wounds;
                }
            }
            return text;
        }
        const bool food = healingSource == kSourceFood || feed;
        if (food && kind == kHealStopped) {
            return {};
        }
        if (healingSource == kSourceFood && kind == kHealStart) {
            const auto* item = foodId ? RE::TESForm::LookupByID(foodId) : nullptr;
            const char* itemName = item ? item->GetName() : nullptr;
            if (!itemName || !*itemName) {
                return InjuryConfig::Render(InjuryConfig::SessionStr("heal_food.eat_unknown"), vars);
            }
            const auto* potion = item->As<RE::AlchemyItem>();
            const bool drink = potion && potion->data.consumptionSound && potion->data.consumptionSound == DrinkSound();
            SKSE::log::debug("food heal {:08X} item:{:08X} sound:{:08X} drink:{}", target->GetFormID(), foodId,
                potion && potion->data.consumptionSound ? potion->data.consumptionSound->GetFormID() : 0, drink);
            vars["item"] = itemName;
            return InjuryConfig::Render(InjuryConfig::SessionStr(drink ? "heal_food.drink" : "heal_food.eat"), vars);
        }
        const std::string casterName = caster ? NameOf(caster) : std::string{};
        const bool named = !casterName.empty() && (healingSource == kSourceSpell || healingSource == kSourceStaff);
        const bool casterCasts = healingSource == kSourceSpell && !casterName.empty();
        const char* nounKey = healingSource == kSourceSpell ? "spell" : healingSource == kSourceStaff ? "staff" : healingSource == kSourcePotion ? "potion" : "magic";
        vars["caster"] = casterName;
        vars["noun"] = InjuryConfig::Str(conf, std::string("narration.heal_events.nouns.") + nounKey, nounKey);
        // names even when healing oneself ("Angi casts ... around Angi"), see NarrationVars
        vars["who"] = name;
        vars["obj"] = name;
        vars["own"] = name + "'s";
        vars["owner"] = named ? casterName + "'s" : "The";
        vars["owner_lc"] = named ? casterName + "'s" : "the";
        vars["progress"] = InjuryConfig::Str(conf, percent < 34 ? "narration.heal_events.progress.low"
                                                  : percent < 67 ? "narration.heal_events.progress.mid"
                                                                 : "narration.heal_events.progress.high");
        const char* key = "stopped";
        switch (kind) {
        case kHealStart:
            key = casterCasts ? "start.caster_casts" : "start.other";
            if (unhurt) {
                const char* soft = casterCasts ? "start_unhurt.caster_casts" : "start_unhurt.other";
                if (const auto text = InjuryConfig::Str(conf, std::string("narration.heal_events.") + soft); !text.empty()) {
                    return InjuryConfig::Render(text, vars);
                }
            }
            break;
        case kPainGone:
            key = healingSource == kSourceNone || food ? "pain_gone.none" : "pain_gone.source";
            break;
        case kFullyHealed:
            key = healingSource == kSourceNone || food ? "full.none" : casterCasts ? "full.caster_casts" : "full.other";
            break;
        default:
            break;
        }
        return InjuryConfig::Render(InjuryConfig::Str(conf, std::string("narration.heal_events.") + key), vars);
    }

    std::string SourceHealGroupText(int healingSource, RE::Actor* caster, const std::vector<RE::Actor*>& targets)
    {
        std::vector<RE::Actor*> list;
        for (auto* t : targets) {
            if (t && std::ranges::find(list, t) == list.end()) {
                list.push_back(t);
            }
        }
        if (list.empty() || healingSource == kSourceFood || healingSource == kSourceFeed) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(list.front()));
        // "Unhurt" is what each target was at its heal start (g_healStart), not now: one may be healed by the time
        // this line is worded.
        bool unhurt = true;
        int conf = -1;
        RE::FormID itemId = 0;
        {
            std::lock_guard lock(g_lock);
            for (auto* t : list) {
                const auto f = g_healStart.find(t->GetFormID());
                if (f != g_healStart.end()) {
                    unhurt = unhurt && f->second.unhurt;
                    if (!itemId) {
                        itemId = f->second.item;
                    }
                } else {
                    const auto it = g_actors.find(t->GetFormID());
                    unhurt = unhurt && (it == g_actors.end() || TotalPoints(it->second) <= 0);
                }
                if (conf < 0) {
                    if (const auto it = g_actors.find(t->GetFormID()); it != g_actors.end() && TotalPoints(it->second) > 0) {
                        conf = HealEventsSource(&it->second);
                    }
                }
            }
            if (conf < 0) {
                conf = HealEventsSource(nullptr);
            }
        }
        std::string names;
        for (std::size_t i = 0; i < list.size(); ++i) {
            names += i == 0 ? NameOf(list[i])
                            : (i + 1 == list.size() ? InjuryConfig::SessionStr("and", " and ") : InjuryConfig::SessionStr("comma", ", ")) + NameOf(list[i]);
        }
        const std::string casterName = caster ? NameOf(caster) : std::string{};
        const bool named = !casterName.empty() && (healingSource == kSourceSpell || healingSource == kSourceStaff);
        const bool casterCasts = healingSource == kSourceSpell && !casterName.empty();
        const char* nounKey = healingSource == kSourceSpell ? "spell" : healingSource == kSourceStaff ? "staff" : healingSource == kSourcePotion ? "potion" : "magic";
        const auto* item = itemId ? RE::TESForm::LookupByID(itemId) : nullptr;
        const char* itemName = item ? item->GetName() : nullptr;
        const std::string noun = InjuryConfig::Str(conf, std::string("narration.heal_events.nouns.") + nounKey, nounKey);
        std::map<std::string, std::string> vars;
        vars["caster"] = casterName;
        vars["names"] = names;
        vars["noun"] = noun;
        vars["spell"] = itemName && *itemName ? itemName : noun;
        vars["owner"] = named ? casterName + "'s" : "The";
        const std::string key = std::string("heal_group.") + (unhurt ? "unhurt." : "") + (casterCasts ? "caster_casts" : "other");
        return InjuryConfig::Render(InjuryConfig::SessionStr(key), vars);
    }

    std::string ActionText(std::string_view sourceId, std::string_view path, RE::Actor* speaker, RE::Actor* target, int count)
    {
        const int source = InjuryConfig::IndexOf(sourceId);
        if (source < 0) {
            return {};
        }
        InjuryConfig::GroupScope groupScope(GroupFor(target));
        const char* times = count == 1 ? "once" : count == 2 ? "twice" : count > 4 ? "many" : "several";
        return InjuryConfig::Render(InjuryConfig::Str(source, path),
            { { "speaker", NameOf(speaker) }, { "target", NameOf(target) },
                { "times", InjuryConfig::Str(source, std::string("narration.summary.times.") + times) } });
    }

    namespace
    {
        std::string SceneLine(std::string_view phase, const std::vector<RE::Actor*>& attackers, const std::vector<RE::Actor*>& victims,
            const std::vector<std::string>& sources, const std::vector<int>& masks, const std::vector<int>& levels);
    }

    std::string SceneText(std::string_view phase, const std::vector<RE::Actor*>& attackers, const std::vector<RE::Actor*>& victims,
        const std::vector<std::string>& sources, const std::vector<int>& masks, const std::vector<int>& levels)
    {
        std::string text = SceneLine(phase, attackers, victims, sources, masks, levels);
        if (text.empty()) {
            return text;
        }
        // A victim that collapsed into bleedout since the last scene line: say so once (session.json "collapse").
        std::vector<RE::Actor*> collapsed;
        {
            std::lock_guard lock(g_lock);
            for (auto* victim : victims) {
                if (victim && std::ranges::find(collapsed, victim) == collapsed.end() && g_collapsePending.erase(victim->GetFormID())) {
                    collapsed.push_back(victim);
                }
            }
        }
        for (auto* victim : collapsed) {
            auto vars = NarrationVars(victim);
            vars["target"] = NameOf(victim);
            const std::string line = InjuryConfig::Render(InjuryConfig::SessionStr("collapse", "{target} collapses."), vars);
            if (!line.empty()) {
                text += " " + line;
            }
        }
        return text;
    }

    namespace
    {
    std::string SceneLine(std::string_view phase, const std::vector<RE::Actor*>& attackers, const std::vector<RE::Actor*>& victims,
        const std::vector<std::string>& sources, const std::vector<int>& masks, const std::vector<int>& levels)
    {
        const std::size_t n = std::min({ attackers.size(), victims.size(), sources.size(), masks.size(), levels.size() });
        struct Pair
        {
            RE::Actor* attacker;
            RE::Actor* victim;
            int source, mask, level;
        };
        std::vector<Pair> pairs;
        for (std::size_t i = 0; i < n; ++i) {
            const int source = InjuryConfig::IndexOf(sources[i]);
            if (source >= 0 && victims[i]) {
                pairs.push_back({ attackers[i], victims[i], source, masks[i], levels[i] });
            }
        }
        if (pairs.empty()) {
            return {};
        }
        const std::string ph = FoldPhase(phase);
        if (ph != "start" && ph != "again" && ph != "switch") {
            SKSE::log::warn("scene text: unknown phase \"{}\"", phase);
            return {};
        }
        if (pairs.size() == 1 && pairs[0].attacker && pairs[0].attacker != pairs[0].victim && (ph == "start" || ph == "again")) {
            const auto& p = pairs[0];
            std::string text = AttackLine(p.source, p.attacker, p.victim, p.mask, p.level, ph == "again", false, ph == "start");
            while (!text.empty() && text.back() == ' ') {
                text.pop_back();
            }
            if (!text.empty() && text.back() != '.' && text.back() != '!' && text.back() != '?') {
                text += '.';
            }
            return text;
        }
        const auto sess = [](int source, const std::string& key) { return InjuryConfig::Str(source, "narration.session." + key); };
        const auto join = [](const std::vector<std::string>& names) {
            std::string out;
            for (std::size_t i = 0; i < names.size(); ++i) {
                out += i == 0 ? names[i]
                              : (i + 1 == names.size() ? InjuryConfig::SessionStr("and", " and ") : InjuryConfig::SessionStr("comma", ", ")) + names[i];
            }
            return out;
        };
        const auto finish = [](std::string text) {
            while (!text.empty() && text.back() == ' ') {
                text.pop_back();
            }
            if (!text.empty() && text.back() != '.' && text.back() != '!' && text.back() != '?') {
                text += '.';
            }
            return text;
        };
        const auto hasAttacker = [](const Pair& p) { return p.attacker && p.attacker != p.victim; };
        const auto feeling = [&](const Pair& p) {
            InjuryConfig::GroupScope groupScope(GroupFor(p.victim));
            auto vars = NarrationVars(p.victim);
            vars["target"] = NameOf(p.victim);
            vars["attacker"] = NameOf(p.attacker);
            vars["parts"] = PartsText(p.source, p.mask);
            vars["noun"] = sess(p.source, "hit_noun");
            return InjuryConfig::Render(InjuryConfig::SessionStr(hasAttacker(p) ? "feeling" : "feeling_none"), vars) +
                   LevelText(InjuryConfig::Find(p.source)->id, p.victim, p.level);
        };
        const auto inlineHit = [&](const Pair& p) {
            InjuryConfig::GroupScope groupScope(GroupFor(p.victim));
            auto vars = NarrationVars(p.victim);
            vars["target"] = NameOf(p.victim);
            vars["parts"] = PartsText(p.source, p.mask);
            return InjuryConfig::Render(InjuryConfig::SessionStr("inline." + ph), vars) +
                   LevelText(InjuryConfig::Find(p.source)->id, p.victim, p.level);
        };

        std::vector<std::string> sentences;
        if (ph == "switch") {
            // one clause per pair: "Bob switches to punching"
            for (const auto& p : pairs) {
                InjuryConfig::GroupScope groupScope(GroupFor(p.victim));
                auto vars = NarrationVars(p.victim);
                vars["target"] = NameOf(p.victim);
                sentences.push_back(NameOf(p.attacker) + " " + InjuryConfig::Render(sess(p.source, "switch"), vars));
            }
        } else {
            std::vector<RE::Actor*> order;  // victims, first seen first
            for (const auto& p : pairs) {
                if (std::ranges::find(order, p.victim) == order.end()) {
                    order.push_back(p.victim);
                }
            }
            for (auto* victim : order) {
                InjuryConfig::GroupScope groupScope(GroupFor(victim));
                std::vector<const Pair*> group;
                std::vector<const Pair*> alone;  // no attacker: its own clause each
                for (const auto& p : pairs) {
                    if (p.victim == victim) {
                        (hasAttacker(p) ? group : alone).push_back(&p);
                    }
                }
                const std::string target = NameOf(victim);
                if (!group.empty()) {
                    std::vector<std::string> names;
                    bool same = true;
                    for (const auto* p : group) {
                        names.push_back(NameOf(p->attacker));
                        same = same && p->source == group.front()->source;
                    }
                    const bool many = group.size() > 1;
                    const int first = group.front()->source;
                    std::string what;
                    if (same) {
                        what = SceneStr(first, std::string("hit.") + ph + (many ? "_many" : ""));
                    } else {
                        what = InjuryConfig::SessionStr("mixed_hit." + ph);
                    }
                    auto vars = NarrationVars(victim);
                    vars["target"] = target;
                    vars["attackers"] = join(names);
                    if (same) {
                        vars["form"] = NarrationForm(first, false);
                    }
                    vars["what"] = InjuryConfig::Render(what, vars);
                    sentences.push_back(InjuryConfig::Render(
                        same ? SceneStr(first, "clause") : InjuryConfig::SessionStr("clause"), vars));
                }
                for (const auto* p : alone) {
                    auto vars = NarrationVars(victim);
                    vars["target"] = target;
                    vars["form"] = NarrationForm(p->source, false);
                    sentences.push_back(target + " " + InjuryConfig::Render(SceneStr(p->source, "no_attacker_hit." + ph), vars));
                }
            }
        }
        if (pairs.size() == 1 && sentences.size() == 1) {
            return finish(sentences.front() + inlineHit(pairs.front()));
        }
        std::string out;
        for (const auto& sentence : sentences) {
            out += finish(sentence) + " ";
        }
        for (const auto& p : pairs) {
            out += finish(inlineHit(p)) + " ";
        }
        return finish(out);
    }
    }

    void SetIncludeSexualParts(bool enabled)
    {
        g_sexualParts = enabled;
        SKSE::log::debug("include sexual parts {}", enabled);
    }

    void SetHoursPerPoint(float hours)
    {
        std::lock_guard lock(g_lock);
        g_hoursPerPoint = std::max(0.05f, hours);
        SKSE::log::debug("hours per point {:.2f}", g_hoursPerPoint);
    }

    void SetRegenRate(float percent)
    {
        std::lock_guard lock(g_lock);
        g_regenRate = std::clamp(percent, 0.0f, 100.0f);
        SKSE::log::debug("regen rate {:.1f}%", g_regenRate);
    }

    void SetInjuryRanges(int minor, int major, int severe)
    {
        std::lock_guard lock(g_lock);
        const int a = std::clamp(minor, 1, 98);
        const int b = std::clamp(major, a + 1, 99);
        const int c = std::clamp(severe, b + 1, 100);
        if (a != minor || b != major || c != severe) {
            SKSE::log::warn("injury ranges {} / {} / {} fixed to {} / {} / {} (1..100, minor < major < severe)", minor, major, severe, a, b, c);
        }
        g_rangeMinor = a;
        g_rangeMajor = b;
        g_rangeSevere = c;
        SKSE::log::debug("injury ranges minor {}% major {}% severe {}%", a, b, c);
    }

    void SetUncausedMinPercent(float percent)
    {
        std::lock_guard lock(g_lock);
        g_uncausedMinPercent = std::clamp(percent, 0.0f, 100.0f);
        SKSE::log::debug("uncaused min percent {:.1f}%", g_uncausedMinPercent);
    }

    void SetSoilChance(float percent)
    {
        g_soilChance = std::clamp(percent, 0.0f, 100.0f);
        SKSE::log::debug("soil chance {:.1f}%", g_soilChance.load());
    }

    void Forget(RE::Actor* actor)
    {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_lock);
        Erase(actor->GetFormID());
        g_uncaused.erase(actor->GetFormID());
    }

    namespace
    {
        void WriteId(SKSE::SerializationInterface* intfc, const std::string& sid)
        {
            intfc->WriteRecordData(static_cast<std::uint16_t>(sid.size()));
            intfc->WriteRecordData(sid.data(), static_cast<std::uint32_t>(sid.size()));
        }

        bool ReadId(SKSE::SerializationInterface* intfc, std::string& sid)
        {
            std::uint16_t length = 0;
            if (!intfc->ReadRecordData(length)) {
                return false;
            }
            sid.assign(length, '\0');
            return length == 0 || intfc->ReadRecordData(sid.data(), length);
        }

        // Real damage per source id: count, then {id, damage x parts}.
        bool ReadReal(SKSE::SerializationInterface* intfc, State& st, int parts)
        {
            std::uint32_t sources = 0;
            if (!intfc->ReadRecordData(sources)) {
                return false;
            }
            for (std::uint32_t s = 0; s < sources; ++s) {
                std::string sid;
                if (!ReadId(intfc, sid)) {
                    return false;
                }
                std::array<std::int32_t, kMaxParts> damage{};
                for (int i = 0; i < parts; ++i) {
                    if (!intfc->ReadRecordData(damage[i])) {
                        return false;
                    }
                }
                if (const int index = InjuryConfig::IndexOf(sid); index >= 0 && !InjuryConfig::IsTorture(index)) {
                    st.real[index] = damage;
                } else {
                    SKSE::log::warn("co-save: injury source \"{}\" is not loaded, its damage is dropped", sid);
                }
            }
            return true;
        }

        // v2 / v3: whipping as {hit, damage, healing, lastHours} per part, then replaced. Only the damage is kept.
        bool ReadOldWhip(SKSE::SerializationInterface* intfc, State& st, int parts)
        {
            const int whip = WhipIndex();
            for (int i = 0; i < parts; ++i) {
                bool hit = false;
                std::int32_t damage = 0;
                std::int32_t healing = 0;
                double lastHours = 0.0;
                if (!intfc->ReadRecordData(hit) || !intfc->ReadRecordData(damage) || !intfc->ReadRecordData(healing) ||
                    !intfc->ReadRecordData(lastHours)) {
                    return false;
                }
                st.lastHours[i] = lastHours;
                if (hit && whip >= 0 && damage > 0) {
                    st.torture[whip][i] = { true, std::min(damage, GetBody().partMax[i]) };
                }
            }
            return intfc->ReadRecordData(st.replaced);
        }

        // v2 .. v6 real points were 1 / capacity of max health (capacity: the torture capacity, 120 for the core
        // parts); v7 real points are 1% of max health. FitRealToHealth trims them to the missing health later.
        void RescaleOldReal(State& st)
        {
            const float factor = 100.0f / static_cast<float>(std::max(1, CapacityTorture()));
            for (auto& source : st.real) {
                for (int i = 0; i < kMaxParts; ++i) {
                    if (source[i] <= 0) {
                        continue;
                    }
                    const int scaled = std::max(1, static_cast<int>(std::lround(source[i] * factor)));
                    source[i] = i == GetBody().lungs ? scaled : std::min(scaled, GetBody().realMax[i]);
                }
            }
        }

        // v4 .. v6: lastHours per part (v6: 12, else 11), replaced, then torture per source id: count, {id, {hit, deficit} x parts}.
        // v4 deficits were healing_max + damage: only the damage is kept.
        bool ReadTorture(SKSE::SerializationInterface* intfc, State& st, std::uint32_t version, int parts)
        {
            for (int i = 0; i < parts; ++i) {
                if (!intfc->ReadRecordData(st.lastHours[i])) {
                    return false;
                }
            }
            std::uint32_t sources = 0;
            if (!intfc->ReadRecordData(st.replaced) || !intfc->ReadRecordData(sources)) {
                return false;
            }
            for (std::uint32_t s = 0; s < sources; ++s) {
                std::string sid;
                if (!ReadId(intfc, sid)) {
                    return false;
                }
                std::array<Cell, kMaxParts> cells{};
                for (int i = 0; i < parts; ++i) {
                    Cell& c = cells[i];
                    if (!intfc->ReadRecordData(c.hit) || !intfc->ReadRecordData(c.deficit)) {
                        return false;
                    }
                    if (version < 5) {
                        c.deficit = std::max(0, c.deficit - kOldHealingMax);
                    }
                    c.deficit = std::min(c.deficit, GetBody().partMax[i]);
                    c.hit = c.hit && c.deficit > 0;
                }
                if (const int index = InjuryConfig::IndexOf(sid); index >= 0 && InjuryConfig::IsTorture(index)) {
                    st.torture[index] = cells;
                } else {
                    SKSE::log::warn("co-save: torture type \"{}\" is not loaded, its wounds are dropped", sid);
                }
            }
            return true;
        }
    }

    void Save(SKSE::SerializationInterface* intfc)
    {
        std::lock_guard lock(g_lock);
        if (!intfc->OpenRecord(kRecord, kRecordVersion)) {
            SKSE::log::error("co-save open failed");
            return;
        }
        intfc->WriteRecordData(static_cast<std::uint32_t>(g_actors.size()));
        SKSE::log::debug("co-save: saving {} actors", g_actors.size());
        InjuryConfig::GroupScope groupScope;
        for (const auto& [id, st] : g_actors) {
            InjuryConfig::SetGroup(st.group);
            const int parts = GetBody().partCount;
            SKSE::log::debug("co-save: {:08X} group:{} torture deficit:{} real points:{}", id, InjuryConfig::GroupName(st.group), Deficit(st),
                RealTotal(st));
            intfc->WriteRecordData(id);
            // v8: group id, part count; then every per-part array holds `parts` entries
            WriteId(intfc, InjuryConfig::GroupName(st.group));
            intfc->WriteRecordData(static_cast<std::uint8_t>(parts));
            for (int i = 0; i < parts; ++i) {
                intfc->WriteRecordData(st.lastHours[i]);
            }
            intfc->WriteRecordData(st.replaced);
            std::uint32_t torture = 0;
            for (int s = 0; s < kMaxSources; ++s) {
                if (SourceHit(st, s) && InjuryConfig::Find(s)) {
                    ++torture;
                }
            }
            intfc->WriteRecordData(torture);
            for (int s = 0; s < kMaxSources; ++s) {
                if (!SourceHit(st, s) || !InjuryConfig::Find(s)) {
                    continue;
                }
                WriteId(intfc, InjuryConfig::Find(s)->id);
                for (int i = 0; i < parts; ++i) {
                    intfc->WriteRecordData(st.torture[s][i].hit);
                    intfc->WriteRecordData(st.torture[s][i].deficit);
                }
            }
            std::uint32_t sources = 0;
            for (int s = 0; s < kMaxSources; ++s) {
                if (RealOnSource(st, s) > 0 && InjuryConfig::Find(s)) {
                    ++sources;
                }
            }
            intfc->WriteRecordData(sources);
            for (int s = 0; s < kMaxSources; ++s) {
                if (RealOnSource(st, s) <= 0 || !InjuryConfig::Find(s)) {
                    continue;
                }
                WriteId(intfc, InjuryConfig::Find(s)->id);
                for (int i = 0; i < parts; ++i) {
                    intfc->WriteRecordData(static_cast<std::int32_t>(st.real[s][i]));
                }
            }
        }
    }

    void Load(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t)
    {
        if (version != kRecordVersion && version != 7 && version != 6 && version != 5 && version != 4 && version != 3 && version != 2) {
            SKSE::log::warn("co-save version {} unsupported, skipped (old wounds are dropped)", version);
            return;
        }
        // v2: 6 parts, sexual parts start empty; v3..v5: 11 parts, the lungs start empty; v6, v7: 12 parts (humanoid);
        // v8: per actor
        const int oldParts = version == 2 ? 6 : version < 6 ? 11 : 12;
        InjuryConfig::GroupScope groupScope(InjuryConfig::kHumanoid);
        std::lock_guard lock(g_lock);
        g_actors.clear();
        g_healers.clear();
        g_healFood.clear();
        g_healFeed.clear();
        g_healStart.clear();
        g_unhurtHealAt.clear();
        g_healEventSource.clear();
        g_regenBank.clear();
        g_healCredit.clear();
        g_tortureCarry.clear();
        g_realCarry.clear();
        g_tortureBatchLast.clear();
        g_lastTorture.clear();
        g_events.clear();
        g_hits.clear();
        g_lastReal.clear();
        g_deaths.clear();
        g_lastScan.clear();
        g_downed.clear();
        g_collapsePending.clear();
        std::uint32_t count = 0;
        if (!intfc->ReadRecordData(count)) {
            return;
        }
        for (std::uint32_t a = 0; a < count; ++a) {
            RE::FormID oldId = 0;
            State st;
            int parts = oldParts;
            if (!intfc->ReadRecordData(oldId)) {
                SKSE::log::error("co-save truncated");
                return;
            }
            InjuryConfig::SetGroup(InjuryConfig::kHumanoid);
            if (version >= 8) {
                std::string group;
                std::uint8_t savedParts = 0;
                if (!ReadId(intfc, group) || !intfc->ReadRecordData(savedParts) || savedParts > kMaxParts) {
                    SKSE::log::error("co-save truncated (group)");
                    return;
                }
                parts = savedParts;
                const int index = InjuryConfig::GroupIndex(group);
                if (index < 0) {
                    SKSE::log::warn("co-save: {:08X} group \"{}\" is not loaded, its wounds load as humanoid", oldId, group);
                }
                st.group = index < 0 ? InjuryConfig::kHumanoid : index;
                InjuryConfig::SetGroup(st.group);
                if (parts != GetBody().partCount) {
                    SKSE::log::warn("co-save: {:08X} group {} had {} parts, now {}: parts past the end are dropped", oldId, group, parts,
                        GetBody().partCount);
                }
            }
            const bool ok = (version >= 4 ? ReadTorture(intfc, st, version, parts) : ReadOldWhip(intfc, st, parts)) &&
                            ReadReal(intfc, st, parts);
            if (!ok) {
                SKSE::log::error("co-save truncated");
                return;
            }
            // a body that shrank since the save: nothing may stay on parts it no longer has
            for (int i = GetBody().partCount; i < kMaxParts; ++i) {
                for (int s = 0; s < kMaxSources; ++s) {
                    st.torture[s][i] = Cell{};
                    st.real[s][i] = 0;
                }
                st.lastHours[i] = 0.0;
            }
            if (version < 7) {
                RescaleOldReal(st);
            }
            ClearTortureIfDone(st);
            RE::FormID id = 0;
            if (intfc->ResolveFormID(oldId, id) && AnyInjury(st)) {
                g_actors[id] = st;
            }
        }
        SKSE::log::info("co-save loaded {} actors (record version {})", g_actors.size(), version);
    }

    void Revert()
    {
        std::lock_guard lock(g_lock);
        g_actors.clear();
        g_uncaused.clear();
        g_healers.clear();
        g_healFood.clear();
        g_healFeed.clear();
        g_healStart.clear();
        g_unhurtHealAt.clear();
        g_healEventSource.clear();
        g_regenBank.clear();
        g_healCredit.clear();
        g_tortureCarry.clear();
        g_realCarry.clear();
        g_tortureBatchLast.clear();
        g_lastTorture.clear();
        g_events.clear();
        g_hits.clear();
        g_hitReleased.clear();
        g_lastScan.clear();
        g_downed.clear();
        g_collapsePending.clear();
        g_syncActors.clear();
        g_syncCasters.clear();
        g_hitVictims.clear();
        g_hitAttackers.clear();
        g_hitUnarmed.clear();
        g_hitCounts.clear();
        g_lastReal.clear();
        g_deaths.clear();
        g_deathVictims.clear();
        g_deathAttackers.clear();
        g_deathSources.clear();
    }
}
