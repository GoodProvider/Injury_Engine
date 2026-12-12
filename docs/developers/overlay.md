# SKSE plugin + Magelight UI overlay

C++ plugin `Injury_Engine.dll` (injury engine, damage classification and healing hooks, Papyrus natives) and the Magelight UI torture overlay.

Quirks: [../../KNOWLEDGEBASE.md](../../KNOWLEDGEBASE.md). JSON: [../reference/json-keys.md](../reference/json-keys.md#overlay-injuryengineupdate).

## Paths

| Path | Role |
|------|------|
| `SKSE_Source/src/plugin.cpp` | Entry, logger (`SKSE\Injury_Engine.log`), messaging, co-save registration |
| `SKSE_Source/src/InjuryEngine.cpp`, `include/InjuryEngine.h` | Per-actor, per-part, per-source injury (torture and health models), real-damage replacement of torture points, health link, co-save, narration text, `StateJson`, `OverlayJson` |
| `SKSE_Source/src/InjuryConfig.cpp`, `include/InjuryConfig.h` | Loads `SKSE/Plugins/Injury_Engine/injuries/*.json` at kDataLoaded (nlohmann-json), dotted-path lookup, `{token}` rendering |
| `SKSE_Source/src/Classifier.cpp`, `include/Classifier.h` | TESHitEvent sink. Which source a hit becomes is the `classify` array in `injuries/*.json` |
| `SKSE/Plugins/Injury_Engine/injuries/` | Injury data and text per source; `guide.md` is the agent-facing editing guide |
| `SKSE_Source/src/Papyrus_Engine.cpp` | Natives bound to `Injury_Engine_Engine.psc` |
| `SKSE_Source/src/Hooks.cpp` | Vtable hooks: `MagicTarget::AddTarget` (healing sources), `Actor::HandleHealthDamage` (vfunc 0x104 on SE / AE, 0x106 on VR) and `ActorValueOwner::ModActorValue` (damage intake, classify, `InjuryEngine::OnDamage`, may reduce the damage) |
| `SKSE_Source/src/Overlay.cpp`, `include/Overlay.h` | Magelight UI view + push |
| `SKSE_Source/src/TruceDecision.cpp`, `include/TruceDecision.h` | `Stop_Fighting` / `Stop_Fighting_by_Yielding`: asks SkyrimNet's decision model (`PublicSendCustomDecisionToLLM`, API v12+; template `accept_truce` or `accept_surrender`) whether the target accepts; answers queued for Papyrus (`TakeTruces`, mod event `Injury_Engine_Truce`). The only file that includes `PublicAPI.h` (it defines its globals) |
| `SKSE_Source/lib/MagelightUI/` | Vendored Magelight UI API header (`MagelightUI_API.h`, MIT) |
| `SKSE/Plugins/Injury_Engine.dll` | Built plugin (copied by the build) |
| `Magelight/Injury_Engine/views/overlay/index.html` | Overlay page under `Data/Magelight/` |

## Build

`make dll` → `cmake --preset release && cmake --build --preset build-release` in `SKSE_Source/`. Needs `VCPKG_ROOT`. CommonLibSSE is MinLL/CommonLibVR 4.39.5 (MIT) from the overlay port `SKSE_Source/vcpkg-ports/commonlibsse-ng-fork` (`vcpkg-configuration.json` `overlay-ports`, `find_package(CommonLibSSE)`); a clean configure builds it, ~6 min. Do not edit `SKSE_Source/build/` or vendored `lib/`. The SkyrimNet public API header comes from the devkit next to this repo: `../../SkyrimNet devkit/CppAPI` (`target_include_directories` in `CMakeLists.txt`, as in SkyrimNet_SexLab). The truce decision needs SkyrimNet API v12+ at run time and a release build (`_DEBUG` builds never touch SkyrimNet's `std::string` results); without it every `Stop_Fighting` offer is refused.

## Natives

Declared in `Scripts/Source/Injury_Engine_Engine.psc`, registered in `Papyrus_Engine.cpp`. Native parameters must use engine types (`RE::Actor*`, `RE::BSFixedString`, …). A signature change means rebuilding the DLL and recompiling the `.psc` and every caller.

## Logging

`Injury_Engine.log` (`plugin.cpp` `InitLog`) starts at `info`. The native `SetVerboseLogging` (setting `injury_engine.debug.verbose_logging`, pushed by `ApplyPluginConfig`) switches the spdlog level to `debug`, so `SKSE::log::debug` lines appear: hook damage, classifier decisions, health taken / converted, taken hits, sync events, overlay pushes, co-save contents. Anything logged before the first `ApplyPluginConfig` (plugin load, `kDataLoaded`, co-save load) is at info level only. Arguments of `debug` calls are still evaluated when the level is `info`, so keep them cheap on hot paths (`ConvertHealth` logs only when points were healed).

## Overlay

- Setting `injury_engine.overlay.enabled` ("Show torture overlay").
- `Overlay::Init` on `kDataLoaded`: `RequestApi4`, `RegisterMod` (modId `Injury_Engine`, minimum host 1.7.1), `CreateViewEx` (absolute path from the exe folder; fullscreen, click-through, hidden, `Layer::Hud`). No `manifest.json`: the DLL owns the view. Magelight UI is a listed requirement; if it is missing or older anyway → a warning, no overlay, everything else works. There is no DOM-ready gate: calls made before the page loads are queued and delivered after it, and the `onEvent` callback only logs.
- The natives `Hit`, `SyncHealth`, `TakeHits` and `Forget` call `Overlay::Notify`, which pushes `OverlayJson` to JS `injuryEngineUpdate(json, seq, reset)` only when it differs from the last push. One pending payload and at most one queued task: the task sends the newest state when it runs. `seq` grows with every push and the page ignores an older one (`InvokeJS` is first in, first out, so `seq` is only a guard). The single pending payload also keeps the view's capped outbound queue from filling while the page loads. `Overlay::Reset` (load, new game, overlay off) is the same call with `reset` true, so it can't overtake an update.
- The view is shown, never focused (a click-through Hud view: no pause, no cursor).
- Page: `#InjuryEnginePanel` with a white title ("Torture Damage", from `whipping.json` `overlay.title`) above `.actor-injuryengine-damage-bars`: one name-only bar per tortured actor, most recently hit first; the bar shows the actor's latest torture type only (`OverlaySource`: open type hit most recently, transient `g_lastTorture`; most points after a load): width = that type's points out of the parts it reaches (`SourceReach`, shared with `TortureHit`), filled in that type's `overlay_colors` by average stage, light blue (`overlay.colors.healing`) while a healing source works on the actor (heal session). Real damage replacing torture damage grows a red segment (`overlay.colors.replaced`) from the left for all of the actor's real damage (`real`, the share of max health its real wounds take), the torture fill following it; an actor with no torture damage left is dropped and the panel hides when nobody has torture damage; the whole overlay fades 3 s after the last change. Numbers, thresholds and colors come from the JSON in every push (the page has no copies).

## Strike chain (running tortures)

`StrikeChain.cpp` runs the strikes of a running torture (`Injury_Engine_TortureSlot`), so swings follow each other without Papyrus overhead. `StartStrikes(attacker, victim, whip, spell)` adds a `BSAnimationGraphEvent` sink to the torturer's graph (re-added on every call, so a 3D reload is covered; a duplicate add is ignored) and a chain entry; `StopStrikes` removes both. The sink only posts tasks (graph events can come off the main thread): `attackStop` sends the next `attackStart` (facing the victim), the whip's `HitFrame` queues a lash pair for `TakeLashes` and sends mod event `Injury_Engine_Lash`. A detached worker thread wakes every 100 ms and, while any chain exists, posts one task that walks them: drops chains whose actors died or unloaded, re-swings after 2 s without a swing (drawing first, 1 s draw wait), and steps spell chains (cast pose `BeginCastRight`, an aimed projectile from the right hand every 0.25 s (see Spell aim), Magicka drained at `CalculateMagickaCost` per second, stop when it can't pay, resume at half of max Magicka; no drain while the game is paused). Not saved; `kPreLoadGame` / `kNewGame` call `StrikeChain::Reset`. Verbose lines: `strike chain …` (start, draw, swing with gap, cast, cast stopped, stop).

- Reach: `StartStrikes(attacker, victim, whip, spell, reach)`. Before each swing the chain measures the distance; above `reach` it does not swing. Up to 2 x reach (`kDriftFactor`) it glides the torturer straight at the victim (`Actor::SetPosition` every frame, `kGlideSpeed` 140 units/s, the worker runs every 16 ms while any chain glides, facing the victim) to min(0.85 x reach, 70 units) and then swings (`stepping in` / `stepped in`). Farther, it sends mod event `Injury_Engine_Close` once (sender = the torturer; `Injury_Engine_TortureSlot.OnTortureClose` walks with `Actions.Approach`) and swings again as soon as the distance is back within reach (`in reach`). Inside the glide range the slot only keeps the stuck teleport.
- Spell aim: each 0.25 s step launches the spell's projectile itself (`Projectile::LaunchData` from the right-hand caster's magic node, `castingSource` right hand, pitch / heading to the victim's `NPC Spine2 [Spn2]`, else 60% of its bound height; verbose `aimed` on a cast's first launch). `CastSpellImmediate` aims along the heading from the hand and missed the victim; it stays only as the fallback when there is no hand node or projectile.
- Spells: the repeated launch is the visual (and lands real ticks when it hits); while no real tick from the torturer came within 0.6 s (`NoteSpellTick`, called by the `ValueModifierEffect` hook), each 0.25 s step applies the torture directly after `g_lock` is released (`Flush`: `MarkQuiet`, `NoteCalm`, `InjuryEngine::OnDamage(victim, torturer, 1, source, false)`, dual secondary AV drain) and refreshes the effect's shader / hit art on the victim once a second. Spell torture points depend on real time between calls, so a real tick and a direct tick in the same window do not double the points.

## Lifecycle

- Plugin load: `Install_Hooks()` (healing-source and damage hooks), co-save callbacks.
- `kDataLoaded`: `InjuryConfig::Load()` (injuries/*.json), `Classifier::Init()` (hit sink), overlay view. The co-save loads after this, so source ids resolve.
- Load / new game: co-save read; Papyrus `PlayerRef.OnPlayerLoadGame` → `Main.Setup` → `ApplyPluginConfig`.
- Dashboard save → `SkyrimNet_OnPluginConfigSaved` → `Main.OnPluginConfigSaved` → `ApplyPluginConfig` (settings pushed to the DLL).

## Damage hooks (verify in game)

`HandleHealthDamage` (Actor vfunc 0x104 on SE / AE, 0x106 on VR) sees melee / ranged hit damage, `ModActorValue` (ActorValueOwner vfunc 6) every other health damage. A thread-local scope stops the nested `ModActorValue` call inside `HandleHealthDamage` from counting twice, and `InjuryEngine::IsInternalDamage()` hides the engine's own `DamageActorValue` calls. With verbose logging on, every intercepted damage is logged as `[hook] ...` in `Injury_Engine.log` (victim, attacker, damage, classified source), followed by the classifier's `classify ...` line: use them to confirm the sign of `HandleHealthDamage`'s damage argument, that melee goes through the hook you expect, and the classifier result.
