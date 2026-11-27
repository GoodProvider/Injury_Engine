# Code review checkpoint 01 (2026-11-26)

Repo `Injury_Engine` · branch `main` · baseline `e3bdc0a` (Release 0.2.3) · not committed.

## Goal

Full code review of the C++ plugin, the Papyrus scripts, the action YAMLs and the dashboard manifest, fixes for what it found, and this checkpoint. The previous review series is [../reviews/checkpoint-02.md](../reviews/checkpoint-02.md).

Reviewed in full: `Hooks.cpp`, `Classifier.cpp`, `InjuryEngine.cpp`, `InjuryConfig.cpp`, `TruceDecision.cpp`, `Papyrus_Engine.cpp`, `Overlay.cpp`, `plugin.cpp`, all five `.psc`, `actions/*.yaml`, `manifest.yaml`.

## Results

Built and deployed: `make dll` (Hooks.cpp and InjuryEngine.cpp rebuilt, copied to `SKSE/Plugins/Injury_Engine.dll` 08:39:34) and `make papyrus` (5 files, no errors). **Not tested in game.**

| # | Finding | Fix |
|---|---|---|
| 1 | **Bug (minor).** `Actions.TortureTarget`: a zero / invalid strike count fell back to 3 in the `if` branch and skipped the `elseif` cap, so with "Maximum lashes per action" at 1 or 2 the action still landed 3 strikes. | Default first, then cap in its own `if` ([Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) `TortureTarget`). |
| 2 | **Log flood (verbose only).** `AddTarget` hook logged every effect application, refused ones too. In the snapshot 2240 of 3115 lines of [Injury_Engine.log](logs/2026-11-26-08-38-40/Injury_Engine.log) (from line 277) are `AddTarget ... added:false` for one cloak effect `1C000D65` cast by the player on 8 actors. | Logs only when the effect was added or is a torture effect; torture source computed once ([Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) `AddTarget::thunk`). |
| 3 | **Robustness.** `InjuryEngine::TakeHits` cleared the four result buffers as soon as a hit was releasable, even if every released hit was then dropped (victim gone) and an empty array came back, against its own "an empty take must not wipe the arrays" rule. Low impact (`hits_draining` serialises the reader). | Buffers filled locally and moved into the globals only when codes is non-empty, like `DrainPendingEvents` ([InjuryEngine.cpp](../../SKSE_Source/src/InjuryEngine.cpp) `TakeHits`). |
| 4 | **Stale comments.** `Engine.psc`: header said six parts / whip wounds, `SyncHealth` source list stopped at 4, `SetOverlayEnabled` said "whipping overlay". `Actions.GuardTruce` named `KEY_TRUCE_WITH` (replaced by the partner lists in 0.1.2). | Comments updated (no code change). |

## Logs

Snapshot [logs/2026-11-26-08-38-40/](logs/2026-11-26-08-38-40/) ([MANIFEST.txt](logs/2026-11-26-08-38-40/MANIFEST.txt)): `Injury_Engine.log`, `Papyrus.0.log`, `Magelight.log`. No Injury_Engine error or warning lines in any of them; the Papyrus errors are other mods' missing scripts. The newest crash log (2026-11-14) is from an earlier session and was not copied.

## Checked, not bugs

So the next review does not redo them:
- The reply gate claim is sent or released on every path of `SceneSend`, `HealSend`, `DeathTick`, `NarrateHealGroup`, `NarrateHits`.
- Co-save v8 load with a body that shrank or grew (arrays sized `kMaxParts`, parts past the end cleared).
- `OnDamage(applied)`: `true` for HandleHealthDamage / ResolveUncaused (health already taken), `false` for ModActorValue / `RealHit` (taken after).
- Hit code packing: 16-bit mask × 10 < 1,000,000, source < 100, fits Int32; Papyrus `MaskOf` / `SourceOfCode` match `EncodeHit` / `QueueHit`.
- Lock order is only `InjuryEngine::g_lock` → `Classifier::g_lock` (`SyncHealth` → `OnStoodUp`); nothing takes them the other way round.
- Papyrus natives are registered non-tasklet, so they run on the game thread; `TruceDecision`'s game-thread-only state and `Overlay::Ready()` hold.
- Every `GetConfig*` path in `Main.psc` is in `manifest.yaml`; the action YAMLs match the `Injury_Engine_Actions` functions and parameter order.

## Still open

- The deferred `g_lock` pass from the October review: actor-value reads (`EffectiveHealth`, `MissingPercent`, `UpdateBleedout`, `LogInjuryPoint`) run under `g_lock`. Only writes are batched (`HealthBatch`). No freeze reported since; left as is.
- Changelog bullets for the next release (release skill): player: "Torture_Target never goes over Maximum lashes per action"; developer: `TakeHits` keeps the last batch's arrays when nothing is released, verbose `AddTarget` line only for added or torture effects.

## Not yet tested

All four changes (the Papyrus and DLL builds succeeded; nothing run in game).

## Next

1. Restart Skyrim (the DLL loads at startup), load a save.
2. Set "Maximum lashes per action" to 2, ask an NPC to torture someone (any count): `Papyrus.0.log` shows `TortureTarget ... strikes:2` and 2 strikes land.
3. With verbose logging on and the cloak spell from this session active: `Injury_Engine.log` has no `AddTarget ... added:false` flood; casting Torture Flames on an NPC still logs `[hook] AddTarget ... torture source:` lines.
4. A short fight and a torture: real hits and torture hits are still narrated (TakeHits change).
5. Bring the logs to the next session; resume from `checkpoints/2026-11-26-review/02-checkpoint.md`.
