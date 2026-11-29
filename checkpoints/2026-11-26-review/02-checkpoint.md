# Code review checkpoint 02 (2026-11-27)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` (review 01 committed) · this session's changes not committed.

## Goal

Commit the review-01 fixes, then deal with the four items the 2026-10-18 v03 review deferred (`checkpoints/reviews/checkpoint-v03.md`, deleted; in git at `4885a13`):
1. `g_lock` held across health changes.
2. The ally override follows what is equipped, not the swing.
3. Real spells lose to an equipped weapon.
4. Config readers never take `Load`'s lock.

## Results

- **Committed** review 01 as `0a1fdcd`: the Torture_Target strike cap, the TakeHits buffers, the AddTarget log, the comment fixes, checkpoint 01 and both log snapshots.
- **Built and deployed** `make dll`: only Hooks.cpp was rebuilt, copied to `SKSE/Plugins/Injury_Engine.dll` at 07:52:46. Papyrus is unchanged. **Not tested in game.**

| # | Item | Outcome |
|---|---|---|
| 1 | Actor-value reads under `InjuryEngine::g_lock` | **Closed, no code (user decision).** Reading health before the lock goes stale while the thread waits. Another thread holding the lock queues a `HealthBatch` loss that lands after its unlock. `ConvertHealth` would then see fake excess health and heal torture points that should stay. The reads under the lock are plain actor-value reads. Every engine action under the lock is already deferred (`ChangeHealth` batch, `SendBleedout` and `Classifier::StopFighting` as SKSE tasks). Recorded in [KNOWLEDGEBASE.md](../../KNOWLEDGEBASE.md), "Health changes under g_lock go through HealthBatch". |
| 2 | Ally override follows equipped gear | **Phase A: order probe deployed.** With verbose logging, [Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) logs every `[hook] ProcessHitData seq:N ...` (37673) and `[hook] fight reaction seq:N ... torture attacker:` (37672). Both draw from one counter (`g_hitSeq`). No behaviour change. Today's fallback is conservative: a real weapon in either hand means not a torture attacker, and the `CombatSink` calm still covers the lash. |
| 3 | Real spells lose to an equipped weapon | **Already fixed, closed.** Real Health value-modifier ticks run inside `Classifier::MagicScope` ([Hooks.cpp](../../SKSE_Source/src/Hooks.cpp) `ModifyEffectActorValue`, "A real Health damage tick"). `Classify` honours that scope before the hit event and the hands ([Classifier.cpp](../../SKSE_Source/src/Classifier.cpp) `Classify`, first check). |
| 4 | Config readers without `Load`'s lock | **Not a bug, closed.** `InjuryConfig::Load` runs once, at kDataLoaded (`plugin.cpp:61`), and the data is read-only after that. Runtime setters are atomic (`g_sexualParts`, `g_soilChance`, `g_bleedoutEnabled`) or take `InjuryEngine::g_lock`. The race cache takes `g_raceLock`. |

## Logs

- The session before this one (2026-11-26 08:44–09:22) was reviewed **in place** before the snapshot. Review-01 fix #2 holds: 151 `[hook] AddTarget` lines, none `added:false`. There were no Injury_Engine errors or warnings. Torture, the scene start, the reply gate, `NarrateRealHits` and the fully healed lines all worked. Those live logs were overwritten by a game session at 07:43 today before they could be copied, so no file backs these findings.
- Snapshot [logs/2026-11-27-07-50-36/](logs/2026-11-27-07-50-36/) ([MANIFEST.txt](logs/2026-11-27-07-50-36/MANIFEST.txt)) holds that short 07:43–07:50 session. [Injury_Engine.log](logs/2026-11-27-07-50-36/Injury_Engine.log) has 371 lines and no errors or warnings, and ends with Coralyn's slap marks fully healed.
- No log snapshot from any session has a `[hook] fight reaction` line. The old debug line was written only when the override fired.

## Not yet tested

- Review-01 fix #1 (Torture_Target cap): `max_strikes` stayed at 10 in the logged sessions.
- Review-01 TakeHits change during a real fight: torture hits were narrated, but there was no real fight.
- The order probe (new).

## Next

1. Start Skyrim (the DLL loads at startup), load a save, and turn on verbose logging (`injury_engine.debug.verbose_logging`).
2. With no weapon drawn, whip a neutral NPC a few times with the Torture Padded Whip, then punch one. In `Injury_Engine.log`, check which comes first for the same victim and attacker: `[hook] ProcessHitData seq:N` or `[hook] fight reaction seq:N+1`.
3. Set "Maximum lashes per action" to 2 and ask an NPC to torture someone: `Papyrus.0.log` shows `TortureTarget ... strikes:2`.
4. Have a short real fight: real hits are narrated.
5. Bring the logs. Next session, if `ProcessHitData` runs first, implement phase B: a per (victim, attacker) swing record from `ProcessHitData` that `FightReaction` uses, falling back to `IsTortureAttacker`. If `FightReaction` runs first, close item 2 as is and remove the probe or leave it verbose-only. Resume from `checkpoints/2026-11-26-review/03-checkpoint.md`.
