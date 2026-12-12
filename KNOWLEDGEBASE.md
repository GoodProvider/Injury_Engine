# KNOWLEDGEBASE

Quirks and lessons for Injury_Engine. Read before changes; append a dated entry (newest first) after a session that found something non-obvious. Entries marked *(from SkyrimNet_SexLab)* were learned there and apply here too.

## Never build JSON in Papyrus string literals: `\"` stays verbatim (2026-12-01, needs in-game verification)

Our compiler (`c:/Skyrim/tools/papyrus-compiler/papyrus.exe`) does not unescape `\"`: the `.pex` string table holds backslash + quote. `External_SetSexualParts` sent `{\"injury_engine\":{\"body\":{\"include_sexual_parts\":TRUE}}}` to `SkyrimNetApi.PatchConfig`. SkyrimNet.log: `parse_error.101 ... last read: '{\'`, and PatchConfig returned False. So the SexLab panel's "enable torture sexual parts" Yes only flipped the DLL flag: `settings.yaml` stayed `false`, SexLab kept reading it as off, and the next config load turned the parts off again. The short literal `"true"` also came back as `TRUE` (case-insensitive interning, see the `BSFixedString` entry). Build the JSON in C++: native `Injury_Engine_Engine.ConfigPatchBool(path, value)` returns `{"a":{"b":{"c":true}}}` for `"a.b.c"`. `Injuries_Decorator`'s empty fallback `{\"sources\":[]}` had the same bug; it now always calls `GetStateJson`, which returns `{"sources":[]}` for None. Check with a byte search of `Scripts/*.pex` for `\"`. *(SkyrimNet_SexLab builds the same kind of literal and its patches land, so it may use a different compiler.)*

## Papyrus IsBleedingOut misses torture bleedout (2026-11-28, needs in-game verification)

The DLL downs a tortured actor only with the `BleedOutStart` graph event (`SendBleedout`); that plays the bleedout idle but leaves the actor's life state alone. Papyrus `Actor.IsBleedingOut()` (CommonLib `Actor::IsBleedingOut`) tests the life state (kBleedout / kEssentialDown), so it stayed False: a running torture never ended on `collapsed`, and `KeepCowering` re-sent `IdleCowering` to the downed victim every 3 s, standing it up (`downed ... stood up, back into bleedout` again and again; checkpoints/2026-11-27-torture-panel/logs/2026-11-28-18-42-35). Use native `Injury_Engine_Engine.IsDowned(actor)` (`g_downed` or life state) in Papyrus, never `IsBleedingOut()`.

Neither the life state nor the graph bool `IsBleedingOut` is a down test on its own (2026-12-12): Diary of Mine stands captured / defeated slaves up with `PlayIdle(BleedOutStop)` (`DOM_Actor.InformIsCaptured`), an animation only, so the life state stays kBleedout / kEssentialDown (saved with the game) on a standing actor. `BeginTorture` refused every panel start on the DOM slaves Coralyn and Nia with `<victim> is down` (checkpoints/2026-12-07-bleed-out/logs/2026-12-12-0758 and 2026-12-12-0805). Checkpoint 04 first blamed the graph bool, wrongly: `IsDowned` returned on the life state before ever reading it. `IsDowned` is now `g_downed`, or life state and graph bool together; a disagreement is logged (verbose: `IsDowned <actor>: life state <n> graph IsBleedingOut <b> health ..., not down`).

## The reply gate starved death lines in combat (2026-10-20, needs in-game verification)

From `checkpoints/to-quite/logs/2026-10-20-11-36-51/`: all 4 deaths had DLL text, but every one went out as an `injury_death` event. A killing blow usually lands 1–2 s after a hit DirectNarration on the same pair. That narration asks the victim to reply, and the victim is now dead. In combat, barks keep the speech queue busy and reset the audio-ended time, so `ClaimNarration` saw neither "replied" nor 15 s of "silence", and the single try fell back to the event. Fix (Papyrus): the gate opens when `last_direct_target` is dead, and a gated death is held for 1 s (`DeathTick`, `KEY_DP_*`) before becoming the event. `ClaimNarration` now logs a closed gate (verbose, at most once a second), and hits log which check failed (`mode` / `cooloff` / `not visible` / `gate`).

## Hits keep landing for a moment at or below zero health, before IsDead (2026-10-20, needs in-game verification)

From `checkpoints/2026-10-20-injury-bands/logs/2026-10-20-09-54-07/Injury_Engine.log` lines 2990–3014: on Feduzdal, a burning hit took health from 5 to -25, which was the killing blow. After it, a piercing hit (-55 → -115, 172 real points) and then a 0.1 nipple sliver still reached `OnDamage`, because `victim->IsDead()` was false. The last hit overwrote `g_lastReal`, so the death text said `piercing part:nipples`. Fix: `OnDamage` (health model) ignores a hit when health before it is at or below 0. Health before = `GetActorValue(kHealth) + amount` when `applied` (HandleHealthDamage, after the damage), else the current value. Torture is not affected.

## An unwounded actor lost its real carry after every hit (2026-10-18, needs in-game verification)

Found in `bug-logs/spell-damage-xamos/03-Injury_Engine.log`: four Iron Sword hits (3.0 health each) on Skadi (max health 550, sexual parts on, one real point = 550 / 165 ≈ 3.33 health) each logged `no new point (carry 2.96)`, and vanilla Flames ticks (0.04) logged `carry 0.04` 366 times. `OnDamage` builds a fresh `State` for an unwounded actor, puts the hit into `st.carry`, and when no point lands `!AnyInjury(st)` erases the State with its carry. So an unwounded actor was only wounded by a single hit worth at least one point: small weapons, high-health actors and damage over time never started a wound. Fix: the carry of an erased State goes to `g_realCarry` (not saved, cleared by `Erase`, load and revert); the next hit on that actor seeds `st.carry` with it, clamped to the health the Health `kDamage` modifier holds minus this hit (health still missing before it; `HandleHealthDamage` runs after the damage, a path that runs before it only undercounts). Not `maxHealth - health`: a temporary Health buff can put health above the permanent max (Skadi at 579.96 / 550 in `checkpoints/spell-damage-xamos/logs/01-Injury_Engine.log`), which made that negative and reset the carry to 0 on every hit. Debug line `carry … from the last hit, … still missing -> …`, so regen and healing drain it. Debug line `carry … kept for the next hit`. Torture already had the same thing (`g_tortureCarry`).

## A buff wearing off read as a fall or a wound (2026-10-18, verified in game for Courage, log 03)

Player report: a follower sneaking along got "Camilla Valerius stumbles." every time the player's Ocato's Recital buffs (Courage, Nightfall) wore off. The supplied logs had no Injury_Engine lines; the diagnosis comes from the code and a local log.
- **`bhkCharacterController::fallStartHeight` is stale between falls.** A standing actor logged `fallTime:0.00 drop:-12613`. The old test (`fallTime > 0` and `drop >= min_drop`) accepted any no-cause Health loss during a brief `fallTime` (a step, a slope) whenever the old start height sat 300+ units above the actor. `ClassifyFall` now also needs `fallTime >= 0.3 s` and `drop <= 686 × max(gravity, 1) × t² + 100` (twice free fall plus slack; `gravity` is the controller member at 0x248, a multiplier). Rejections log the reason at debug; accepted landings log `landing ...` at info.
- **A buff ending is not a wound.** A Recover-flagged Health effect with a negative change (`ValueModifierEffect::ModifyActorValue` 0x20, non-torture only) or a negative `kTemporary` Health `ModActorValue` marks the actor (`Classifier::NoteBuffChange`). Attacker-less Health damage inside that effect call (`BuffScope`) or within 1 s of the mark passes through with no classification, and `ResolveUncaused` drops a held chunk with a mark within 2.5 s. Always-on line: `[buff] <hook> <id> ... not a wound` (throttled).
- **Answered by the 0.1.2 repro (`bug-logs/spell-damage-xamos/02-*`):** a mod Courage (MGEF 851E56CE, re-applied every second by Ocato's Recital) ending reached **only** an attacker-less `HandleHealthDamage(-30)`: no 0x20 Recover call, no vtable `kTemporary` change, so no mark, and `ResolveUncaused` landed `stuck:30` (top = health before = 115, health 85/85) as a severe generic wound. Fix, independent of the effect archetype: `HandleHealthDamage` runs after the damage, so real damage is already in the Health `kDamage` modifier; when the reported loss exceeds `-GetActorValueModifier(kDamage, kHealth)` by more than 0.5, the loss is max health shrinking and passes through as a buff change (`[buff] ... shrink:true`, also marks the actor). `ResolveUncaused` caps `top` at the current max health. A real no-cause loss in the same call as a buff ending is skipped (accepted).
- **Verified (`bug-logs/spell-damage-xamos/03-Injury_Engine.log`):** Courage on Skadi, refreshed and worn off: `[buff] HandleHealthDamage ... value:-30 ... damageMod:0.0 shrink:true` and `value:-25 ... health:580.0/550.0 ... shrink:true`, no `uncaused ... landed`, no wound. The health left above max after the buff is pulled down by `SyncHealth` on the next wound (an internal `ModActorValue`), which is expected.

## Review v02 fixes: Papyrus threads, stale sessions, swing-based melee (2026-10-18, needs in-game verification)

Every native this DLL registers runs on the game thread, so the calling Papyrus thread yields, and so does any call on an actor (`IsDead`, `GetDistance`). Another `OnInjury` / `OnUpdate` thread on the Main quest can run at each of those points. Rules that came out of the review:
- **Take + read native pairs need a drain flag.** `hits_draining`, `sync_draining` (SyncHealth / TakeSyncEvents → SyncActors / SyncCasters) and `deaths_draining` (TakeDeaths → DeathVictims / ...). `OnUpdate` skips its `SyncHealth` for that tick while another thread drains. An empty take never clears the C++ result arrays. Those arrays hold FormIDs now, resolved in the read native, so a deleted summon is `None`, not a dangling pointer.
- **Scene / heal indices go stale across any yield.** Find the pair again by its actors (`SceneIndexOf`, `HealFind`) after a yielding call before writing to its lists.
- **Real-time stamps don't survive a relaunch.** `Setup` drops every torture pair and heal session (`ClearSessions`), and a stamp in the future counts as expired. `KEY_IN_ACTION` has a refreshed stamp (`in_action_time`), so a load mid-`Torture_Target` no longer swallows that NPC's real lashes.
- **ProcessHitData classifies the swing**, `HitData.weapon` (null = fists), through `Classifier::ClassifyMelee`, never the equipped gear or a live spell effect. Its "already handled" mark is per victim, cross-thread and used once (`MarkHandled` / `TakeHandled`).
- **A stored Torture Padded Whip hit event no longer answers every damage call in its 0.6 s window.** `Classify` falls through to the hands loop, the live torture effect and drowning.
- **Classify rules are resolved to FormIDs once in `Classifier::Init`.** Damage hooks compare ids. The old by-name `LookupForm` walked the whole file list on every tick.
- **Queued combat stops re-check** the calm / truce on the game thread, so `Start_Fighting` (`ForgetCalm` / `ForgetTruces`) in between wins. `kPreLoadGame` / `kNewGame` call `Classifier::ResetSession` (truces, hit / effect / calm caches, friend-hit flags). A background timer releases friend-hit flags when the sync loop is not running.
- **Truce answers carry a ticket.** A late LLM or message-box answer for a request that timed out, was replaced, or belongs to an earlier load is ignored.
- **Overlay pushes carry a sequence number** and the page drops older ones. A reset is the same `injuryEngineUpdate` call (`reset` true).
- **Config hardening.** A wrong field type skips that classify rule or that source's hook block, not the whole load. A non-bool `npc` / `combat` skips the rule. `overlay.order` is range-checked. Every part's region index is checked after load (missing `sexual_parts.json`).
- With sexual parts on, `ActiveParts()` is 11, so the lungs are never a torture part or in the health capacity. Drowning still reaches them through `PartActive`.
- **Not changed:** the release DLL stays `/MT`. The UCRT allocates from the process heap, so a SkyrimNet `std::string` freed here is safe in release (SexLab ships the same way). Debug builds still skip those calls (`CrossDllStdStringSafe`).

## Freeze: g_lock held across VisitEffects (2026-10-16, needs in-game verification)

The game froze (no crash log) while Bob held Torture Flames on Angi just after she went into torture bleedout. `Injury_Engine.log` and `Papyrus.0.log` stopped at the same second, but `SkyrimNet.log` threads kept writing for 15 s, so the game thread was blocked rather than crashed. Likely an ABBA deadlock. The 1 s healing scan task (`SyncHealth` → SKSE task) took `InjuryEngine::g_lock` and then walked the actor's effects (`MagicTarget::VisitEffects`, the engine's effect list lock). A torture tick runs inside the engine's effect update and waits for `g_lock` in the `ModifyEffectActorValue` hook (`OnDamage`). Fix: `CollectHealingEffects` walks the effects without `g_lock` and copies caster handle + item, and only then does the task lock and call `Seen`. `NoteHealingSource` also sends its mod event after unlocking. Rule: never hold `g_lock` (or Classifier's locks) across an engine call that takes engine locks (effect walks, casting, `SendEvent`). If a freeze happens again, turn on verbose logging and check the last line; the next suspects are `ConvertHealth` / `TakeHealth` changing health under `g_lock`.

## Torture Padded Whip weapon hits are zeroed in ProcessHitData (2026-10-15, needs in-game verification)

The whip's own weapon hit was real damage: `Classify` returns `-1` (ignore) for it, so `ProcessHitData` skipped it and `HandleHealthDamage` kept all of it. Base damage is 1, but perks, power attacks and sneak attacks multiply it, and it lands below the torture floor, so a tortured victim could be whipped to death the same way Angi was punched to death in v07. Fix (v09): `ProcessHitData` also zeroes a hit with ignore result + `physicalMelee` (no `OnDamage`; the lash ENCH → `OnLash` brings the torture), and `HandleHealthDamage` gives back anything that still lands (`HandledByProcessHit`). Not verified: whether the lash ENCH still applies when `totalDamage` is 0 before the original call. If lashes stop landing, remove the zeroing and keep only the restore.

## Torture punches are zeroed in ProcessHitData; torture bleedout (2026-10-15, needs in-game verification)

A torture punch killed Angi (12:57 run). Every punch was `punching`, but the last one was a power attack (`amount:20.0`) at 5/150 health. It killed her before `HandleHealthDamage` could give the health back (the entry below). Health had also dropped below the 10% floor (21.9 → 14.0 → 5.0) when `TakeHealth` could take nothing, so part of the punch damage was not being given back. The path is unknown because verbose logging was off. Fix (v08): a call hook at `RelocationID(37673, 38627)` + `VariantOffset(0x3C0, 0x4A8)` (the `ProcessHitData(Actor*, HitData&)` call that D7ry's combat mods hook; guarded by the `E8` opcode check, skipped on VR) classifies the hit. For a torture melee hit it calls `OnDamage` with `HitData.totalDamage`, then zeroes `totalDamage`, `physicalDamage` and `bonusHealthDamageMult` before the original runs. A `HandleHealthDamage` call for that hit within 100 ms on the same thread only restores health (`HandledByProcessHit`). Also new: torture bleedout. The animation events `BleedOutStart` / `BleedOutStop` go through `NotifyAnimationGraph` on an SKSE task, and graph bool `IsBleedingOut` is used to put a victim back down if the AI stood them up. Not verified: whether the graph variable exists on every skeleton (if `GetGraphVariableBool` fails, nothing is re-sent), and how the player behaves as the victim.

## A lethal real hit at the floor kills before torture is replaced (accepted, 2026-10-15)

A sword hit on Angi, held at the 10% floor by torture (15/150), killed her: `death ... under torture, last real hit: none`, no `health:` line. `HandleHealthDamage` reports health already taken, so a hit that is lethal by itself kills before the hook runs, and `OnDamage` returns early for a dead victim (nothing replaced or logged). Kill moves can do the same. Accepted for now. Possible fix if ever wanted: cap `HitData.totalDamage` to `health - 1` for tortured victims in the `ProcessHitData` call (37673 / 38627; verify the offsets) and settle the overflow in `HandleHealthDamage`.

## ValueModifierEffect::ModifyActorValue gets kNone as its actor value (2026-10-15)

The vfunc 0x20 hook on `VTABLE_ValueModifierEffect` / `VTABLE_DualValueModifierEffect` is called on every tick, but its `a_actorValue` argument is always `kNone` (`av:-1` in the log). The effect's real value is the member `ValueModifierEffect::actorValue` (0x90, set by `SetActorValue`, slot 0x19): 24 (Health) for the torture MGEFs. Filtering on the argument let every tick through; read `a_av != kNone ? a_av : this->actorValue`. Confirmed in game (12:03 run): torture Flames / Frostbite / Sparks ticks were blocked (`change:+0.000`) with the real caster as attacker.

## HandleHealthDamage runs after the damage: torture spells killed (2026-10-15)

Torture Flames killed Angi four times, also from full health with no whip. A probe logged health before / after the original `Actor::HandleHealthDamage` call for torture ticks: health was **already lower on entry** (148.7, 138.4, 128.7 … one call per second) and the original call took **0**. `HandleHealthDamage` reports a health change already made; the argument we zeroed changed nothing, and the spell's full damage (~7%/s) went through while torture points landed at 1–2 a second. `ActorValueOwner::ModActorValue` (slot 6) never saw these ticks at all. The "Someone" attacker comes from `HandleHealthDamage` with a null attacker. First fix attempt (11:21 run, Angi died again): a hook on `ValueModifierEffect::ModifyActorValue` (vfunc 0x20 on `VTABLE_ValueModifierEffect` and `VTABLE_DualValueModifierEffect`) seemed to block nothing; probes later showed it *is* called and the MGEF match (and AddTarget's `NoteEffect`) works, but the AV argument is `kNone` (entry above). Current fix (11:27 build): `HandleHealthDamage` is called on every tick with the amount just taken, so after the original call it **gives back** `amount - kept` (`InjuryEngine::RestoreHealth`, internal scope). Torture ticks are fully restored (`TakeHealth` applies the floor-limited loss), and real hits get back the share torture wounds absorbed, which also covers punches and the "real damage replaces torture wounds" reduction. Limits: a tick that is lethal by itself has already killed before the notification; a tick classified wrongly (`generic` on the first tick after a re-cast, before any hit event) is not restored beyond the torture share. **Confirmed** (11:38 run: Angi lived, every tick restored). Final state (11:52 build, confirmed 12:03): torture spell ticks are blocked at the effect hook before they land, so they no longer reach `HandleHealthDamage`, the re-cast `generic` tick is gone, and the restore stays as the safety net for punches, real hits replacing torture, and any tick the effect hook misses. Diagnostics are now verbose-only `[hook] ... torture` / `[hook] effect` lines.

## Torture Padded Whip in one hand let a torture spell in the other kill (2026-10-15)

Superseded by the entry above (the real cause). Torture Flames killed a whipped NPC: health went from 10.6% (the floor holds at 10%) to death in about 3 s. `Injury_Engine.log` had the classified `fire` torture lines but no `health:` line and no `death ... by` line. First theory: once the spell's `TESHitEvent` is older than `kHitWindow`, `Classify` falls back to the caster's equipped objects, and it returned the first hand that matched, right hand first. The Torture Padded Whip matches as `-1` (ignore), and the hooks hand `-1` straight to the game, so every `HandleHealthDamage` beam tick between hit events did full vanilla damage. Now `Classify` looks at both hands: a hand whose "Torture" spell matches the victim's live torture effect wins, then any real match, and the whip's `-1` only when nothing else matches and no torture effect is live. Symptom to look for if torture ever kills again: health below the floor with no `health:` / death lines means a negative classify result let the damage through. **Unconfirmed:** the next play test (11:01) died the same way with this change in, so the whip theory is at most part of it. A diagnostic build logs `[hook] AddTarget`, `hit event ...`, health before / after `HandleHealthDamage`, the `ModActorValue` calls skipped while nested or internal, and (info, always) `death ... under torture`; a verbose repro is pending. Also seen in both runs: no `torture effect: victim ... source fire` line, so the AddTarget hook never noted 0x813.

## Torture is not aggression: spell flags and the whip's combat start (2026-10-15)

A spell counts as hostile when any of its effects has the MGEF `Hostile` flag, including hidden perk effects. The torture spells (0x816–0x818) carry vanilla Flames / Frostbite / Sparks perk and slow effects (Intense Flames fear 0F392F, Frost slow 0B729D, Deep Freeze 0F3934, Disintegrate 0F3F0C), all `Hostile`. These are now non-hostile copies 0x822–0x825 (conditions, scripts, art unchanged; copied from a Spriggit dump of Skyrim.esm, written with English-only `Name`), and 0x813–0x815 lost `Hostile` too. Keep `Detrimental` on any health effect: `IsHealing` treats a health ValueModifier that is not detrimental as healing. The Torture Padded Whip already had WEAP `NonHostile`, yet a whipped NPC still entered combat: the WEAP flag does not cover melee hits. The real decision is `GetFactionFightReaction(victim, attacker)` called from the hit handler (SE 37672 +0x187, AE 38626 +0x182, the site Simple Offence Suppression hooks): neutral = the hit is an attack. The DLL now answers ally for whip lashes and sets `kIgnoreFriendlyHits` on the victim (released 3 s after the last lash and before saves), so no combat starts. The calm below came first and stays as the fallback: it worked, but a frame late (combat visibly started, then stopped). The DLL now calms it: `Classifier` records each torture hit (hit sink: whip or a torture spell; damage hook: every torture-classified hit) and a `TESCombatEvent` sink stops the victim's combat (`StopCombat` + `StopCombatAndAlarmOnActor`, SKSE task) when it starts against that attacker within 3 s, in either order (a combat start waits 1 s for the hit). Actors already fighting send no combat start, so they keep fighting. Unverified in game: whether the alarm on the player (bounty) also clears, and whether a friendly victim's allies still join.

## Stop_Fighting / Start_Fighting and the torture calm (2026-10-15)

Papyrus `StopCombat` alone does not stick on a hostile NPC: its Aggression makes it pick the fight up again on the next detection. An accepted `Stop_Fighting` therefore sets Aggression 0 (restored after 24 game hours, or by `Start_Fighting`); a refused one only stops combat, so the fight may resume (by design). The stop is the torture calm's (`StopCombat` + `StopCombatAndAlarmOnActor`), as an SKSE task. The calm itself (entry above) would cancel a `Start_Fighting` issued within 3 s of a torture hit between the same pair (the combat start lands inside `kCalmWindow`), and the lash's `kIgnoreFriendlyHits` flag would keep the target from treating hits as attacks, so `Start_Fighting` calls `ForgetCalm` first. Unverified in game: whether `StartCombat` sticks for a follower ordered against an ally, and whether SkyrimNet finds decision templates under `external/goodprovider.injuryengine/prompts/decisions/`.

## Spriggit leaves out alias ID 0: every other quest alias needs an explicit `ID` (2026-11-27)

A hand-written quest JSON whose aliases carry no `"ID"` gives every alias ID 0. The scripts bound to aliases 1..n then fail on every load with `Unable to bind script <X> (<X>->ReferenceAlias->Alias) to <nullptr alias> (1) on <nullptr quest> (FE05C826) because their base types do not match`, and `GetAlias(1..n)` returns None. Only alias 0 works. Write `"ID": 1` … `n` (Spriggit omits only 0) and round-trip with `convert-from-plugin` to confirm. Seen with `Injury_Engine_Torture` 0x826 Torturer1..4: only one torture could run.

## Torture method lists in action YAML come from native decorators (2026-11-27)

Action `description` strings are rendered by Inja with `npc.UUID` (SkyrimNet_SexLab `SEXLAB_STOP` → `helpers/sexlab/none_stop`). Parameter descriptions are rendered too (SeverActions uses `{{ player.name }}` there), but this is **not yet verified in game for this mod**: if `openrouter_input.log` shows a raw `{{ ... }}`, put a static list back in the `type` description. Papyrus decorators can return empty in action context (see below), so `TortureMethods.cpp` registers native ones (`PublicRegisterDecorator`, API v5+). Their callbacks run on SkyrimNet threads, so they only read a cache; inventory and spell checks run in an `AddTask`. The first render for an actor gets the safe default (hand methods, plus whip when `require_whip` is off).

## LLM actions are YAML, not Papyrus RegisterAction (2026-10-15)

The four actions are YAML in `external/goodprovider.injuryengine/actions/` (as in SkyrimNet_SexLab). `questEditorId: Injury_Engine` (QUST 0x800), `scriptName: Injury_Engine_Actions`; `executionFunctionName` is a **non-global** member, and `parameterMapping` entries are passed positionally (`speaker` first; a dynamic `target` arrives as `Actor`, other dynamic params as `String`). YAML eligibility only tests the speaker (`currentActor`) and can't use Papyrus decorators, so the functions re-check the player / dead / target. Cost of the switch: `Torture_Target`'s type list and strike range are static (`whip|pinch|slap|pull|punch`, `1..10`); torture types another mod adds through injury JSON (`action.alias`) are not offered by the action, and `max_strikes` only caps. A save that ran the old Papyrus `RegisterAction` may keep those registrations until the game restarts. Unverified in game: that SkyrimNet loads the YAML from this plugin folder and passes the `strikes` string correctly.

## Injury JSON shadowed by a stale copy in MO2 overwrite (2026-10-11)

MO2 overwrite wins over the mod folder, so an old `overwrite/SKSE/Plugins/Injury_Engine/injuries/` (left by a tool run under MO2) silently replaces the repo JSON. Seen with files from before `classify` existed: whipping still worked (it needs no classify rule), but Torture Sparks did plain damage with no hit or narration. Symptoms in `Injury_Engine.log`: `generic.json missing` although generic.json is listed as loaded, no `Classifier: torture MGEF ...` lines, and now `injuries: no classify rules in ...`. Fix: move the folder out of overwrite.

## Torture spells: classify MGEF before resist health (2026-10-11)

`Torture` spells list the torture MGEF first and a vanilla resist effect second. `Classifier::Init` resolves `effect_file` / `effect_id` to a runtime form id (`LookupForm`, else ESL `0xFE000000 | (smallFileCompileIndex << 12) | localId`). `MatchMagic` prefers that torture MGEF over resist-only health rules (`shocking`, …); vanilla Flames / Frostbite / Sparks stay health. `OnTortureDamage` lands one point on the first tick of `fire` / `frost` / `shock` beams. `Main.NarrateHits` sends `SceneSend("start", …)` immediately on the first registered hit of any torture source (method change uses `start` again, not `switch`).

## DirectNarration reenters Papyrus during SceneTick (2026-10-11)

`SkyrimNetApi.DirectNarration` can run other scripts (eligibility checks, and so on) before it returns. If `SceneTick` marks torture pairs as started only after `SceneSend`, a nested `OnUpdate` still sees `SC_PENDING` and sends the same `start` line twice. Claim state before `SceneSend` (`SC_RUNNING` for starts, clear `KEY_SC_SWITCH` for method changes) and ignore a nested `SceneTick` with `scene_tick_active`.

## Concentration torture beams use HandleHealthDamage per tick (2026-10-11)

Sparks / Flames / Frostbite `Torture` are concentration spells with a projectile; each tick can arrive in `Actor::HandleHealthDamage`, not only in `ModActorValue`. Those ticks must **not** set `physicalMelee` (they land `hook.points_per_second` points per real second like other spell torture). When the hit form is a projectile or otherwise fails `ClassifyForm`, `Classifier` must prefer the live `Torture` effect from `g_torture` over guessing unarmed `punching` on an out-of-combat NPC with empty hands.

## Never walk active effects from damage hooks (2026-10-10)

`ModActorValue` / `HandleHealthDamage` hooks run inside the engine's own active-effect update (a value-modifier effect applying damage). A nested `VisitActiveEffects` / `GetActiveEffectList` walk there crashes when effects are dispelled in the same update (`SkyrimSE+0FAEDF5`, `mov rax,[rcx]` reading 0x1, `MagicTarget::EffectVisitor` on the stack; seen right after removing a DD armbinder). Track effects as they land instead: `Classifier::NoteEffect` (AddTarget hook) and hit events feed `g_torture`, read back within `kTortureWindow`.

## Torture replaced the whip model; hooked torture needs in-game verification (2026-10-09)

Whipping is now one of eight `model: "torture"` types (`"whip"` is still read as torture). Each (type, part) holds torture points (0 .. part max); a part counts only its **largest** type for the health hold, the overlay and the stage. Healing lowers the part's maximum and clamps every type to it (slap 3, pinch 4, fire 1, heal 2 gives 2 / 2 / 1), so a heal costs exactly the health the torture took, mixed types or not; healing-source health left over below a point is kept as `g_healCredit` and never taken back as regen; real damage replacing torture lowers the maximum by one and clamps every type to it (convert 2 gives 2 / 2 / 1). A hit on a type that sits below the part's maximum costs no health. Co-save record 5. Record 4 stored `healing_max (11) + damage`, so it loads as `max(0, deficit - 11)`; records 2 / 3 load as whipping damage only. The old healing range (recovering / mostly healed) is gone: a part healing from severe goes through the heal levels low, mid, high on the same points. Unverified, check the `classify` / `torture damage` lines with verbose logging: (1) fire / frost / shock torture comes only from the "Torture" spells (MGEF 0x813–0x815, copies of vanilla Flames / Frostbite / Sparks effects; matched by form, in or out of combat; vanilla spells are always real damage); (2) concentration spells may tick after the 0.6 s `TESHitEvent` window, so `Classifier` falls back to scanning the victim's active effects for a torture MGEF; (3) an out-of-combat punch is classified before combat starts (the attacker's `IsInCombat()` at the hit); (4) the hooks return 0 for torture, so the game applies no damage and `TakeHealth` applies the floor-limited torture loss instead. **(4) was false for `HandleHealthDamage`; see 2026-10-15.** `kMaxSources` is 32 (8 torture + 8 health files already filled 16).

## Magelight view path (2026-11-01)

The page is **`Data/Magelight/Injury_Engine/views/overlay/index.html`**, not under `SKSE/Plugins/`; the folder name equals the `modId`. `htmlPath` must be absolute and UTF-8 (`GetModuleFileNameW`, exe folder + `Data\Magelight\...`), which MO2's virtual filesystem resolves to this repo's `Magelight/`. `make release` copies `Magelight/` into the package. A missing file logs `Overlay: page load failed`. The overlay is a click-through `Layer::Hud` view, which the host refuses UI mode, so it can't pause the game or take the cursor.

## `InvokeJS` is in order but its queue is capped (2026-11-01)

`InvokeJS` works from any thread and each view has one first-in, first-out outbound queue. The queue has a cap and drops new calls when full, logging once, so `Overlay::Push` keeps one pending payload and one queued task, and a whole state goes out as **one** call to one JS entry point (`injuryEngineUpdate(json, seq, reset)`). `seq` stayed from the PrismaUI port, where invokes could land out of order; it is now only a guard.

## `window.prompt` / `confirm` do nothing in Ultralight (from SkyrimNet_SexLab, 2026-09-27)

Ultralight returns as if cancelled, under Magelight UI too. Build text entry and confirmations in HTML.

## Magelight: no DOM-ready gate, hidden pages pause, text gamma differs (2026-11-01)

From the host source (Magelight 1.7.1), not yet seen in game. (1) The DOM-ready callback runs inside a frame (in Present or on Magelight's page thread); calling SKSE `AddTask` there can hang on VR (`MagelightUI_API.h`, threading contract). A hidden view's DOM ready can also come about a second after a load. `IsViewValid` is true right after creation and calls made before the page loads are queued, so the overlay has no gate and no DOM-ready callback. (2) Hidden pages pause from host 1.5.0: CSS transitions stop, timers and `InvokeJS` keep running. The page's logic uses `setTimeout` / `setInterval`, never `transitionend`; a fade interrupted by a hide finishes on the next show. (3) Magelight runs Ultralight 2.0 with text gamma 2.2 (PrismaUI's 1.4 used 1.8), so bar labels may look slightly different. `fontGamma` in `Magelight.json` belongs to the player: do not change it for this.

## Papyrus default args are filled at the caller's compile (from SkyrimNet_SexLab)

Adding a parameter (even with a default) needs every caller recompiled, or the stale `.pex` logs `Expected N, got M` and the call returns None. Pass every argument in cross-script calls. See [docs/reference/papyrus-rules.md](docs/reference/papyrus-rules.md).

## ESL FormIDs are signed in Papyrus (from SkyrimNet_SexLab, 2026-09-15)

`0xFE057894` arrives as `-33195884`. C++ must `static_cast<uint32_t>` before `LookupByID`.

## SKSE native params must use engine types (from SkyrimNet_SexLab, 2026-07-25)

Natives take `RE::Actor*`, `RE::BSFixedString`, etc. Mismatched types fail to bind or crash.

## The .pex and the .dll deploy in opposite directions (from SkyrimNet_SexLab, 2026-09-23)

`compile: papyrus` writes `.pex` into this repo's `Scripts/`; the DLL build copies into this repo's `SKSE/Plugins/`. Whatever the game loads comes from the MO2 mod folder — confirm the game is reading this folder (not an installed release copy) before concluding a fix "did not work".

## Action eligibility cannot use Papyrus decorators (from SkyrimNet_SexLab, 2026-09-14)

`CallDecoratorDirect` returns empty on a cache miss. Use inventory, factions, globals, or Papyrus eligibility functions (as `Whip_IsEligible` does).

## Papyrus runs while a focused pausing view pauses the game (from SkyrimNet_SexLab, 2026-09-28)

Paused game time does not stop Papyrus. Not an issue for the Show-only overlay, but matters if a focused panel is ever added.

## RenderTemplate binds its variable as a string; SkyrimNet inja has no `lower` / `+` (2026-10-04)

`SkyrimNetApi.RenderTemplate(name, "heal", json)` sets `heal` to the JSON *string*: SkyrimNet.log shows `variable 'heal.kind' not found`, the template silently takes its last `else` branch, and the result passes the "Error" / `{{` checks. Load the template with `RenderTemplate` (logic inside `{% raw %}`), then render with `ParseString(source, "heal", json)`, which parses JSON. SkyrimNet's inja also lacks `lower()` and string `+` (`variable 'add' not found`); write joined phrases inline with `{% if %}` blocks, and send ints rather than Papyrus string literals (those get re-cased, e.g. `Start`, `SPELL`). Check `SkyrimNet.log` for `PromptEngineRender.cpp` "missing variable(s)" after any helper prompt change.

## inja array literals are parsed as JSON: no variables inside `[...]` (2026-10-04)

`join([heal.caster, "'s ", noun], "")` fails the whole render while parsing, not just its branch: `PromptEngineRender.cpp ... RenderTemplateString: Exception during rendering: [json.exception.parse_error.101] ... last read: '[h'`. Every heal narration fell back to the Papyrus sentence. Only constant arrays work; build phrases inline (`{% if named_caster %}{{ heal.caster }}'s{% else %}the{% endif %} {{ noun }}`).

## Health ratio must cover the full deficit, or the wounded level goes negative (2026-10-04)

`Deficit()` is damage **plus missing healing** per part, so its maximum is 6 × (20 + 11) = 186, not 6 × 20. With `/ 120`, a deficit of 180 gave `wounded:-35`; the regen take-back pushed health to -21.5 (bleedout), and when health came back (bleedout recovery jumped it to full) the whole deficit converted in one 0.2 s tick: "pain gone" and "fully healed" at once. `Ratio()` now divides by `kPartCount * kMaxDeficit`, and `ConvertHealth` clamps the wounded level to `kHealthFloor`.

## CommonLibSSE: `GetActiveEffectList()` is unreliable on VR; use `VisitActiveEffects` (2026-10-05, updated 2026-10-09)

In cross-runtime builds (SE+AE+VR, our default) `MagicTarget::GetActiveEffectList()` is non-virtual. On alandtse v11 (`62a1936`) it returned nullptr on VR, still compiled, and failed silently; on MinLL 4.39.5 VR gets a thread-local snapshot that is only valid until the next call. Walk active effects with `MagicTarget::VisitActiveEffects` (the engine's own walk, correct on every runtime).

## CommonLibSSE moved to MIT MinLL/CommonLibVR 4.39.5 via overlay port (2026-10-09)

`SKSE_Source/vcpkg-ports/commonlibsse-ng-fork` pins `MinLL/CommonLibVR` 4.39.5 (`550cc4f`, MIT; branched from v4.39.3, the last MIT CommonLibVR, upstream is GPL-3.0 from v5.0.0) and adds SE 1.7.99 / 1.7.104. It is a copy of `../SkyrimNet_SexLab/extern/vcpkg-ports/commonlibsse-ng-fork` (also used by Leashed and DOM); bump all copies together. Before this the plugin `add_subdirectory`'d SexLab's alandtse v11.0.0 (GPL-3.0, not compatible with the Skyrim EULA). The portfile fetches ValveSoftware/openvr into `extern/openvr` (the GitHub tarball leaves the submodule empty) and builds with `SKSE_SUPPORT_XBYAK=off` (no xbyak: the vtable hooks use `write_vfunc`, and the two call hooks, `GetFactionFightReaction` and `ProcessHitData`, use `write_call<5>` from one `SKSE::AllocTrampoline(28)`). `CMakeLists.txt` uses `find_package(CommonLibSSE CONFIG REQUIRED)` plus `find_package(directxtk)` (named in CommonLib's link interface). After switching, delete `SKSE_Source/build/release` (its cache still holds `CommonLibPath`). Plugin source needed no API changes.

## Injury data lives in `SKSE/Plugins/Injury_Engine/injuries/*.json`; the DLL reads them at kDataLoaded (2026-10-06)

`InjuryConfig::Load` looks next to the DLL (`<dll dir>/Injury_Engine/injuries/`, falling back to `Data/SKSE/Plugins/Injury_Engine/injuries/` under the working directory), so under MO2 the folder must be in the mod's `SKSE/Plugins/`. A JSON file that fails to parse is skipped and named in `Injury_Engine.log` (`injuries: <file> skipped: ...`); a missing `whipping.json` disables whipping, a missing `generic.json` stops unclassifiable damage being tracked. Source indices follow load order (whipping first, then by file name) and are session-local: the co-save stores source **ids**, never indices. `injuries/guide.md` is not loaded. Edits need a game restart. `manifest.yaml` (dashboard schema) still has to mirror the `defaults` block of `whipping.json`.

## Real damage replaces whip damage; the damage hooks need in-game verification (2026-10-06)

Whip points hold health down by `deficit × 0.9 × max / 186`; real points are worth `max / 120` health each (6 parts × 20 = 100% of max). A real hit while whip points remain is cut by `min(damage, whip hold)` **inside the hook** (the original is called with the reduced amount), the same health worth of whip points is removed and real points added on the same part (one attack = one part, whipped parts first, spilling to another part only when full), so health only drops once all whip wounds are replaced and the 10% floor never blocks real damage. Unverified assumptions, turn on `injury_engine.debug.verbose_logging` and check the `[hook] ...` lines in `Injury_Engine.log`: (1) `Actor::HandleHealthDamage` (vfunc 0x104 on SE / AE, 0x106 on VR) receives the damage as a positive amount (the code uses `fabs` and keeps the sign); (2) melee damage reaches `HandleHealthDamage`, everything else `ActorValueOwner::ModActorValue(kDamage, Health)` (vfunc 6); (3) a nested `ModActorValue` call inside `HandleHealthDamage` is ignored through a thread-local scope, so a damage that reaches both is not counted twice; (4) `TESHitEvent` may fire after the damage, so `Classifier::Classify` falls back to the attacker's equipped weapon, then to unarmed (people bludgeoning, creatures mauling), then `generic`. Damage the engine does itself (`TakeHealth`, regen take-back) is wrapped in `InternalScope` and never classified.

## Papyrus: `key` is reserved, native strings come back case-folded risk (2026-10-06)

A Papyrus parameter named `key` fails to compile ("key is not a variable"); use `setting` or similar. Strings returned by natives are `BSFixedString` and Papyrus interns strings case-insensitively (the reason `kind` / `source` travel as numbers); narration text from `HitText` / `HealMapText` is long and unique enough that this has not shown up, but if a sentence ever comes back with odd casing, return it through a different channel (e.g. `std::string` registered as a plain string). Short Papyrus string literals do flip case: `Actions.TortureStatus` returned the role `"torturer"` as `Torturer` and the methods `fire` / `frost` / `shock` as `Fire` / `Frost` / `Shock` (2026-11-29; whichever spelling the string table met first wins), and the SexLab torture panel's exact `===` compare missed a running torture. Any JS / C++ consumer of Papyrus-built strings must compare case-insensitively (the panel's `parseStatus` lowercases).

## CommonLibSSE vtable slot comments are hex (2026-10-06)

`// 104` next to `Actor::HandleHealthDamage` in `RE/A/Actor.h` means slot `0x104` (260). Hooking decimal `104` (`0x68`, `Unk_68`, called every movement update) crashed the game a second after loading a save, inside our thunk (`Classifier::Classify` read the bogus "attacker" argument), with a call stack through actor movement / `bhkCharacterProxy` and no `[hook]` log line. Always write vtable indices in hex (`0x104`, `0x6`, `0x1`), exactly as the CommonLib comment shows.

## SkyrimNet has no silent-narration call; events are the silent path (2026-10-06)

`SkyrimNetApi` offers `DirectNarration` (forces a reply) and `RegisterEvent` / `RegisterShortLivedEvent` (recorded, nobody is made to speak); there is no "silent" flag. Natural healing events (`pain_gone.none` / `full.none`) use `RegisterShortLivedEvent` so it is in the LLM's recent history (for `event_ttl`) without anyone remarking on it; non-whip hits are short-lived events too. Since 2026-10-06 every event this mod sends is a `RegisterShortLivedEvent` (`event_ttl`); permanent history comes only from DirectNarrations (scene and heal-session lines, summaries).

## Papyrus builds trace arguments even when the trace is gated (2026-10-06)

Papyrus has no lazy evaluation: `Verbose("f", "x:" + victim.GetDistance(a))` makes the native call and the string even with verbose logging off. Wrap any verbose trace whose message calls a native, measures distance or loops in `if verbose_logging` (see `docs/developers/papyrus.md`). The same holds in C++ for `SKSE::log::debug` arguments (spdlog drops the line but the arguments are evaluated), so keep debug lines off per-tick paths unless something changed.

## Names passed into natives arrive with another mod's casing (2026-10-09)

The case-folding risk above happened in the other direction: SkyrimNet_SexLab passed `"pussy"` to `External_Damage`, and `PartIndex` received `"Pussy"` (the BSFixedString pool had interned that spelling first). The case-sensitive compare failed, so the slap landed on a random part ("slaps Nina's pussy… Nina's right arm is slapped"). `InjuryEngine::PartIndex` and `InjuryConfig::IndexOf` (source ids) now compare with `InjuryConfig::IEquals`. Any native that matches a Papyrus string against names from JSON must use it.

## Torture scene phase strings arrive as Start / End (2026-10-11)

`Main.SceneTick` passes `"start"` and `"end"` into `Engine.SceneText`; Papyrus re-interns them as `"Start"` and `"End"` (same pool as `Start` / `SPELL` in the note above). `"again"` is unchanged. `InjuryEngine::SceneText` folds the phase to lowercase before comparing or building `session.json` paths (`hit.start`, `inline.end`, …). Without that, the first combined torture line was only the attacker name plus `narration.hit.levels` (e.g. `Bob , the small flame passed slowly…`).

## Sessions are exclusive per victim (2026-10-11)

A torture scene and a heal session used to run side by side, so the scene's periodic `again` lines followed the heal `start` line. Now a different activity silently closes the open session: `HealOpen` and non-torture `NarrateRealHits` call `ClearTortureScene`; torture and real hits call `ClearHealBatch`. `TakeHits` also carries classifier torture (punching, fire, frost, shock), so `NarrateRealHits` checks `IsTorture` before clearing the scene.

## RegisterForSingleUpdate replaces a pending update (2026-10-11)

Each hooked hit called `StartSync` → `RegisterForSingleUpdate(0.2)`, which resets the timer. A concentration torture beam postponed `OnUpdate` until the hits paused, so short-lived `torture_hit` events lagged seconds behind damage. `StartSync` now sets `sync_pending` and skips scheduling when an update is already waiting; `OnInjury` drains `TakeHits`, `TakeQueuedHealActors`, and `TakeSyncEvents` immediately so short-lived events land in the same frame as the hook.

## Removed Papyrus-to-DLL contract needs both rebuilt (stale .pex)

Removing a scene phase (the torture "end" line) from `InjuryEngine::SceneText` and `Main.psc` only works if `compile: papyrus` is rerun as well as `make dll`. A stale `.pex` still calls `SceneText("end", ...)`; the new DLL has no such branch, so the generic path rendered `"Bob , and it is too much. ..."` (empty `hit.end` / `inline.end` plus the level text) about 13 s after the last hit. `SceneText` now returns an empty string with a warning for any phase other than start / again / switch, and `SceneSend` skips empty lines. Symptom of a stale `.pex`: half-rendered scene lines; compare `Scripts/*.pex` timestamps with `Scripts/Source/*.psc`.

## Injury point log lines are throttled (skipped:N)

`LogInjuryPoint` writes at most one `torture:` / `health:` line per second per category + attacker + victim + source; hits in between only increment a counter, and the next logged line ends with `skipped:<n>`. The part is not in the key, so the shown part is just the first hit after the window. A final burst's count is only reported if another line for that key follows. Use `injury_engine.debug.verbose_logging` debug lines (`hit`, `real hit`) when every hit matters.

- **Narration log format:** `Injury_Engine.log` lines are `[hh:mm:ss] <category>:<direct|event|short>:<start|switch|update|finish> <text>`. Scene / heal phases map again->update, end->finish; one-shot lines default to `start`. `Engine.LogLine` takes (category, narrationType, sessionType, text), so DLL and .pex must be deployed together.

## TakeHits / HitVictims race across Papyrus threads (2026-10-11)

`TakeHits` fills a shared C++ buffer that `HitVictims` / `HitAttackers` / `HitUnarmed` read afterwards. Each hooked hit fires `Injury_Engine_Injury`, so several `OnInjury` threads (plus `OnUpdate`) ran `NarrateRealHits` at once. One thread's `TakeHits` cleared the arrays (even when it took nothing) while another was between `TakeHits` and `HitVictims`, so whole batches died with `Array index N is out of range` at `NarrateRealHits`. The first shock batch, the one that sends the scene `start`, was lost this way. Now `TakeHits` returns early without clearing when the queue is empty, and `NarrateRealHits` is guarded by `hits_draining` and loops until `TakeHits` is empty. Any native pair of the form "take + read parallel arrays" needs the same guard.

## The attacker's equipped object can be a spell (2026-10-11)

`Classifier::Classify` falls back to the attacker's equipped objects once the hit event is older than `kHitWindow`. With "Torture Sparks" equipped, that matched shock and set `physicalMelee = true`, so every spell tick (each frame) landed a full melee hit: ~45 points a second instead of `hook.points_per_second`, health to the floor in 3 s, and ~50 Papyrus events a second that delayed narration by several seconds. Only an equipped weapon (`IsWeapon()`) counts as melee now.

## Per-hit Papyrus narration lags behind fast hits (2026-10-11)

Every queued hit used to get its own `NarrateRealHits` → `NarrateHits` pass (HitText, scene StorageUtil, visibility, short-lived event). At about 2 hits a second (spell ticks, quick whipping) Papyrus fell behind and `torture:short` lines came 1 to 6 s after the hit, and several shorts with the same event id (same attacker, victim, method) landed in one second although SkyrimNet keeps only the last. Now the queue merges in C++: hits of one victim, attacker and source collapse into one entry (`count`, latest part and level) and `TakeHits` releases one per key per second; a real (health) hit also releases that victim's held torture hits. Scripted strikes (`OnLash`, `Torture`) go through `QueueHit` so they are gated the same way. A merged entry narrates as "again and again" (`count` > 1).

## VisitActiveEffects calls the wrong function on AE (2026-10-11)

With `ENABLE_SKYRIM_VR` (our multi-runtime CommonLib build), `MagicTarget::VisitActiveEffects` / `ForEachActiveEffect` call `REL::ID(33756)`, the SE-only id. On AE (1.6.1170) that id is an unrelated function, so every scan crashed (`SkyrimSE.exe+0FAEDF5`, `mov rax,[rcx]`, same garbage rcx each time, call stack 82307 <- 33756 <- our DLL). It was first blamed on dying summons and off-thread walks; moving the scan into an SKSE task and adding null checks did not help. Fix: use `MagicTarget::VisitEffects(ForEachActiveEffectVisitor&)` (`RELOCATION_ID(33756, 34540)`) with our own visitor class. Never use `VisitActiveEffects` in this build. The scan still runs as an SKSE task on live actors only.

## Vanilla hit barks block SkyrimNet speech (2026-10-11)

A whip or torture hit on a friendly or neutral NPC triggered vanilla combat barks ("What are you doing?", "I'm on your side!"), which hold the actor's voice and delay SkyrimNet lines. Fix (data, no vanilla override): quest `Injury_Engine_QuietDialogue` (0x81B, priority 100) owns Combat topics of subtype Hit / Assault / AssaultNC (0x81C–0x81E), each with one silent INFO (empty text, no voice) conditioned on `HasMagicEffect Injury_Engine_QuietMarker` (0x819) on the speaker. The marker lasts 3 s: the Torture Padded Whip ENCH (0x811) applies it in the hit itself, and the DLL (`Classifier::MarkQuiet`, from the damage hooks for every torture-classified hit) casts SPEL 0x81A as an SKSE task, because casting inside the damage hook is inside the effect update. Unverified: whether a deferred cast lands before the engine picks the first bark of a punch or spell (later hits within 3 s are covered), and whether the vanilla lines come from other subtypes too (add a topic of that subtype if one still plays). Three friendly hits out of combat can still turn a non-follower hostile (engine friend-hit counter, not dialogue). Spriggit layout for dialogue: `DialogTopics/<EditorID> - <id>_<plugin>/RecordData.json` plus `Responses/<id>_<plugin>.json`; a flat `DialogTopics/*.json` is silently ignored. A Start Game Enabled quest with dialogue needs `Seq/Injury_Engine.seq` (uint32 form ids of such quests in file order, here `0x0100081B`; regenerate with xEdit "Create SEQ File" when adding one).

## Killing blows: TESDeathEvent fires twice (2026-10-11)

`TESDeathEvent` is sent when an actor starts dying (`dead` false) and again when it is fully dead (`dead` true). The death narration (`InjuryEngine` death sink) takes the victim's last-real-hit record on whichever comes first, so the second event finds nothing and the line is sent once. The record must be no older than 5 real seconds (kill moves take a while), and only health sources have `death` text. Essential actors that go into bleedout do not die, so they get no death line. Unverified: whether every kill move's final health loss passes through the damage hooks (if not, the earlier swing's record still covers it within 5 s).

## Rename SkyrimNet_Whipped → Injury_Engine resets saves (2026-10-14)

The plugin, DLL, scripts, config and folders were renamed from `SkyrimNet_Whipped` to `Injury_Engine` before the first release, with no migration. The SKSE co-save record is keyed by plugin name, so injuries saved under the old DLL are not loaded. The Papyrus scripts also changed names (`Injury_Engine_*`), so quest state on the Main quest (StorageUtil scene / heal lists, `in_action`) starts empty. Local form ids `0x800`–`0x821` and `Seq/Injury_Engine.seq` (a rename only; it holds local ids) are unchanged. Old copies of `SkyrimNet_Whipped.dll`, `SkyrimNet_Whipped.esp` or `SkyrimNet_Whipped_*.pex` in MO2 overwrite or another mod would load next to the new files: remove them. Siblings that look up the plugin by name (SkyrimNet_Leashed, SkyrimNet_SexLab) must be rebuilt for `Injury_Engine.esp` / `Injury_Engine_Main` (see their `injury-engine-handoff.md`). A SkyrimNet prompt editor override of an Injury_Engine prompt under `overwrite/SKSE/Plugins/SkyrimNet/overlay/prompts/` also keeps the old names (see "A SkyrimNet prompt editor override shadows the plugin prompt").

The repo / MO2 folder itself was then renamed `mods\SkyrimNet_Whipped` → `mods\Injury_Engine` (MO2 profile `modlist.txt` entry too). After any folder move, delete `SKSE_Source\build\`: its CMakeCache holds absolute paths and will not reconfigure in the new location.

## Random torture picks skip full parts (2026-10-15)

`TortureHit` used to pick a weighted random part for every point, full or not. A point on a full part adds nothing (the cell is clamped to `partMax`), so filling the last parts took a long random tail: a held torture spell needed well over the 60 s that `points_per_second` 2 implies. Random picks now skip parts where `PartFull` (torture + real) while any other part can take a point; requested parts (`HitPart`, a melee hit's extra points) are unchanged. Time to full is now capacity / rate: fire / frost / shock ship `points_per_second` 8, so 120 points take about 15 s (about 19 s with sexual parts on). **Confirmed** (12:23 run): Torture Flames took Angi from full to the 10% floor in about 15 s, and the floor held at 15.0/150 while casting continued.

## Torture punches and combat
The unarmed `punching` rule matches only while the attacker is out of combat. If vanilla combat ever starts (a punch read as an assault), every following punch becomes real `bludgeoning` and can kill. `FightReaction` therefore treats out-of-combat torture punches like whip lashes (ally + `kIgnoreFriendlyHits`). Combat started by SkyrimNet actions does not pass through the hit handler. In combat a punch is always real `bludgeoning` (2026-10-26). The setting `injury_engine.body.punch_combat_health`, which kept in-combat punches as torture by default, was removed: vanilla mages that run out of magicka fight with fists, so a player fighting mages (Fellglow Keep) took torture damage, and healing in combat made the health bar jump. Only the torture spells and the padded whip are torture in combat. A `Start_Fighting` brawl is now real damage and can kill.

## Other mods' torture weapons are weapon-type weapons
Diary of Mine's "Slap with hand" (`DOMSlap`, DiaryOfMine.esm 0x404724) is a OneHandSword WEAP, and so are its "Padded whip" (0x31678F) and "Punishment Cane" (0x108EC3). Classified by weapon type alone they are real `slashing` and can kill. A `weapon_file` / `weapon_id` classify rule names the form; `MatchWeapon` checks it before the type, in or out of combat (`slapping.json` ships the slap; the DOM whip and cane have no rule yet). **Unconfirmed in game** (2026-10-26).

## Native Yes / No message box (player truce answers)
This CommonLib fork has no `MessageBoxData::QueueMessage` member. `TruceDecision.cpp` builds the box the way the SkyMessage plugin does: `MessageDataFactoryManager::GetCreator<MessageBoxData>(InterfaceStrings::messageBoxData)->Create()`, sets `bodyText`, `buttonText`, `callback` (`IMessageBoxCallback::Run(button)`, button 0 = Yes), `cancelButtonIndex` 1 + `isCancellable` (Esc = No), then calls `REL::RelocationID(51422, 52271)` (SE / AE; no VR id, so VR refuses). `Run` hops to the game thread with `AddTask` before touching `g_inFlight`. **Unconfirmed in game.**

## The speech queue is empty while SkyrimNet is still answering (2026-10-15)
`GetSpeechQueueSize() == 0` right after a DirectNarration does not mean SkyrimNet is free. The LLM is still generating the reply, and nothing is queued until the reply text arrives. Narrating again then stacks lines with no dialogue between them. The player path's `PurgeDialogue(true)` made it worse, because it dropped the reply to the line before (22:43–22:47 log: four torture directs in 30 s and the same start sent twice in one second, from `NarrateHits` and `SceneTick` racing on one pending pair). The reply signal is `GetTimeSinceLastAudioEnded()` (ms): a line that ended at least `REPLY_MIN_DELAY` after our narration, with the queue empty, is the answer. With TTS off no audio ends, so only `reply_timeout` (silence) opens the gate. See `Main.ClaimNarration`. **Unconfirmed in game.**

## An accepted surrender does not end the fight by itself (2026-10-16)
Log from 08:36–08:41: Angi (`Start_Fighting` → player) was punched into torture bleedout, yielded while downed, and the player accepted. The one `StopCombat` came during bleedout. When the player healed her she stood up (`downed ... recovered`) and punched again 3 s later. Aggression 0 only keeps an actor from *starting* fights. It doesn't end hostility it already has toward the player (combat memory, `kAngryWithPlayer`). Fix: the truce guard (`Classifier::NoteTruce`). The combat sink stops any combat start between the pair, `OnStoodUp` stops combat again after bleedout ends, and truce stops clear `kAngryWithPlayer`. **Unconfirmed in game.** The `truce:` lines in `Injury_Engine.log` will show which path caught it.

Truce guard rules after the 2026-10-16 review: `g_truce` is keyed by the pair (lower id, higher id), so an actor can hold several truces and every guard works both ways. Expired pairs are pruned; the map is never cleared wholesale except on kPreLoadGame / kNewGame, because a later truce must not outlive loading an earlier save. Papyrus saves the partner (`KEY_TRUCE_WITH`) only in `GuardTruce`, on acceptance, with the same end time as `NoteTruce`, so a refused surrender leaves no guard after a load. Since 2026-10-18 StorageUtil keeps every partner per NPC (`truce_partners` / `truce_partner_until`), so each truce is noted again on load. `Start_Fighting` calls `ForgetTruces` on both actors, matching `RestoreAggression`. `AskTruce` from a speaker that is already waiting: same target is ignored, another target gets an immediate refusal; a waiting request stops blocking after 60 real seconds.

Torture bleedout: when the last torture is gone (healed or replaced by real damage) the actor is released, except at health 0 or below. That bleedout belongs to the game (an essential actor), and a `BleedOutStop` would stand it up.

## Torture bleedout fought SexLab / OStim for the actor (2026-10-20)
Log from 21:05–21:06: Seirida was tortured into bleedout (21:05:46), then SexLab took her as a victim (`SetActor` 21:06:11, AnimationStart 21:06:18). The SexLab animation cleared the graph bool `IsBleedingOut`, so the once-a-second recheck took that as "the AI stood her up" and sent `BleedOutStart` again (`downed 00029613 stood up, back into bleedout` at 21:06:18 / :19 / :22). She could not reach or hold the SexLab position. SexLab P+ puts scene actors in `SexLabAnimatingFaction` (SexLab.esm 0xE50F) in `sslActorAlias.OnDoPrepare`, before pathing and AnimationStart. OStim uses `OStimActorCountFaction` (OStim.esp 0xECA). Fix: `UpdateBleedout` releases a downed actor in either faction (`BleedOutStop` only while `IsBleedingOut` is still true) and does not put scene actors down. A queued `BleedOutStart` re-checks on the game thread. After the scene the normal rule applies again. **Unconfirmed in game.**

## Pronouns in narration are read as the player (2026-10-17)
Player report: a follower answered narrations of NPCs hurt in a fight the party was not in as if the player had been hurt ("someone was hit in the leg"). The lead clause named both actors, but the level / death / heal sentences after it used `{he}` / `{his}`, and `NameOf` returned "Someone" for an unnamed actor. Narration and event text now names actors only: injury JSON under `narration` / `death` uses `{name}`, `InjuryEngine.cpp` `NarrationVars` renders any pronoun placeholder as the name (for mod JSON), self-heals no longer switch to pronouns, and `NameOf` falls back to base name, then race. Real-damage DirectNarrations also need `PairVisible` now (out of sight: short-lived event). **Unconfirmed in game.**

## papyrus-compiler header order (2026-10-16)

Papyrus is compiled with `c:/Skyrim/tools/papyrus-compiler/papyrus.exe` (VS Code task `compile: papyrus`, `.vscode/tasks.json`), not Pyro. When a script exists in several `-h` dirs, the **last** `-h` wins, the reverse of Pyro's import order. With SKSE64 first and vanilla `Data/Source/Scripts` last, the vanilla `Math` / `Form` / `Actor` hid the SKSE functions: 93 errors (`undefined identifier Math`, `undefined function GetDisplayName` / `RegisterForModEvent`). Order: vanilla, PapyrusUtil, SkyrimNet, SKSE64. A failed compile writes no `.pex`.

## Drowning has no attacker and no hit form (2026-10-17)
Vanilla drowning (about 20 s under water, then health drains every second until the actor surfaces) arrives in the health hooks like a landing: no `TESHitEvent`, no attacker. `Classifier::ClassifyDrown` runs before `ClassifyFall` in that branch and calls it drowning when `Actor::BOOL_FLAGS::kUnderwater` is set (it is in `boolFlags`, not `boolBits`; `kInWater` / `kSwimming` are in `boolBits`) or `GetSubmergedLevel(z, cell) >= 0.85`, and the WaterBreathing AV is 0. Which signal is reliable for NPCs is not confirmed: the verbose log prints `underwater / swimming / underWaterTimer / submerged / waterBreathing` on each such tick. The lungs (part 11) are outside the health capacity and uncapped; their stage is lung points / `CapacityDamage()` (share of max health).

**2026-10-17 game run:** the player nearly drowned with no narration, and `Injury_Engine.log` had no line for it at all (no `health:`, no `uncaused`). The ticks most likely never reached `HandleHealthDamage` or ActorValueOwner 0x06. An always-on `[probe]` (info level, at most one line per second per hook and actor, logged only while the actor shows a water signal) now sits in `HandleHealthDamage`, AV 0x06, and pass-through hooks on AV 0x05 `ModBaseActorValue` / 0x07 `SetActorValue`, to find the path. **2026-11-06:** drowning verified in game by the user; the `[probe]` lines and the pass-through 0x05 / 0x07 hooks are removed (`ReadDrownSignals` stays, `ClassifyDrown` uses it).

## A loop under g_lock froze the game with no crash log (2026-10-17)
Player report: the game froze (no crash log, no CTD) twice, each time right after a Fireball hit a horker that wolves had mauled. The dump showed one actor-update worker thread stuck in `InjuryEngine::OnDamage` (from the `HandleHealthDamage` hook) and the main thread waiting on that worker. The part loop in `OnDamage` had a no-progress case: every tortured part already at its maximum and what was left of the hit smaller than one torture point. Neither "replace a torture point" nor "add to carry" could fire, and `PickPart` returned a tortured part first even when it was full, so it picked the same kind of part forever while holding `g_lock`. The torture point came from the Fireball's second damage call being read as `punching` (no usable hit event, the caster's hands empty, out of combat).

Fix: `PickPart(..., canReplace)` skips full tortured parts when the rest can't replace a point (and the carry loop passes `false`, so a real point never lands on a full part); it also skips switched-off parts; the loop stops after 1000 rounds with an `error` log line; `Classifier::NoteEffect` records real health-damage spell effects with their caster (`g_realMagic`) and `Classify` uses them before the unarmed rule. Rule for any loop in the damage hooks: it runs on the game's worker threads, so every round must make progress, and it needs a round guard. A hang there looks like a freeze, not a crash.

## Real and torture points are two scales (2026-10-20)

Since co-save version 7 a real (health) point is 1% of max health on any part (`realMax` 100 / 10 / 5), while a torture point stays `woundShare / CapacityTorture` of max health (20-point parts). Never add `RealOnPart` and `PartTorture` directly: torture fullness converts real points by health worth (`PartFullTorture`), real fullness ignores torture (`PartFullReal`, cap = missing health %). The real cap reads the Health `kDamage` modifier, so a caller that takes the health after `OnDamage` must pass `applied = false`, or the hit itself is missing from the cap.

## A SkyrimNet prompt editor override shadows the plugin prompt (2026-10-20)

Saving a prompt in SkyrimNet's dashboard prompt editor writes a copy to `overwrite/SKSE/Plugins/SkyrimNet/overlay/prompts/<same path>` (older copies go to `overlay/_history/`), and that copy wins over `external/goodprovider.injuryengine/prompts/...` from then on. It survives renames and prompt updates. A 2026-10-09 copy of `submodules/character_bio/0420_injury_looks.prompt` still called the pre-rename decorator `skyrimnet_whipped_injuries`, so every bio render logged `variable 'skyrimnet_whipped_injuries' not found` and `Failed to render bio template` (SkyrimNet.log), and wound looks and the healed line never reached the LLM. Fix: remove the overlay file (or revert it in the editor). When a prompt change "does nothing", first look for a same-named file under `overlay/prompts/`.

Unrelated, same log: `MemoryGenerator.cpp ... Failed to parse LLM response as JSON` with a garbage `Raw response` (e.g. `Bob's` after an `Empty completion` failover) is the memory model / provider, not Injury_Engine; SkyrimNet skips that segment.

## Outbound torture / heal mod events (2026-10-23)

Other mods (SkyrimNet_DOM) learn about torture and heals only through `Injury_Engine_Torture` and `Injury_Engine_HealStart` (see `docs/developers/papyrus.md`). Any new path that lands torture hits must reach `NotifyTorture` exactly once, either through `NarrateHits` or directly when it skips narration. Otherwise DOM ends the punishment early: DOM's pain punishment stops after one update tick with no hit.

## Ambient self-heals reach AddTarget as healing spells (2026-10-24)

Other mods' regen / ability spells on NPCs (log: `heal start <npc> source:1 caster:<same npc> points:0` every 3-5 s) look like a heal to `NoteHealingSource` and, with the 1 s `kSourceLinger`, opened a new heal session each time ("casts a warm yellow swirling light around X"). `Seen` now skips an unhurt, non-player actor healed by itself (debug line `ambient self-heal skipped ... item:`) and allows one unhurt start per actor per 60 s (`g_unhurtHealAt`). Food is exempt from the self filter, not from the gap.

## One cast, several healed targets: one group line (2026-10-24)

An area heal (Greater Heal) reaches `AddTarget` once per target, so each target queued its own `kHealStart` and its own start line; the reply gate lets one DirectNarration through, so followers only heard about the first target (usually the player) and said the player puts themself first. `DrainPendingEvents` now holds a heal start (source != none) for `kHealGroupWindow` (0.35 s) so siblings arrive together. `Main.NarrateSyncCodes` groups starts with the same caster and source (two or more targets; food excluded) and `NarrateHealGroup` sends ONE short-lived event plus ONE DirectNarration from `Engine.SourceHealGroupText` (`session.json` `heal_group.*`, `{caster} {spell} {names} {noun} {owner}`; spell name from `g_healItem`). Each target still gets a silent heal session (`HealOpen(..., send = False)`) and the per-target `Injury_Engine_HealStart` mod event. A single target keeps the old per-target path. If a group still splits into two lines in the log, targets straggled past the window.

## Held sync events need a live sync loop; group line facts are taken at heal start (2026-10-24)

`DrainPendingEvents` holds a heal start for `kHealGroupWindow` (0.35 s). The loop in `Main.OnUpdate` stays alive for it because `TrackedCount()` counts `g_events`: a held event is never stranded (a review claimed it could be; it cannot). Keep `g_events` in that count when changing it. The group line is worded after the hold, when a target may already be healed, so `unhurt` and the item come from `g_healStart` (recorded in `Seen`, pruned by age, not erased with the actor), and `Main.SameHealCast` groups only same caster + source + item (`Engine.HealItem`); no caster never groups.

## Health changes under g_lock go through HealthBatch (2026-11-05, needs in-game verification)

The 2026-10-16 freeze note named `ConvertHealth` / `TakeHealth` as the next suspects: they (and `HealPart`) called `DamageActorValue` / `RestoreActorValue` while holding `InjuryEngine::g_lock`, and `SyncHealth` holds that lock for its whole loop while damage hooks on other threads wait for it. These calls now go through `ChangeHealth`. When a `HealthBatch` is open on the thread (in `SyncHealth`, `HitPoints`, the locked block of `OnTortureDamage` and `HealPart`), the change waits in the batch and is applied under `InternalScope` after the unlock. The batch is declared before the `lock_guard`, so it is destroyed after it. Reads made while changes are still pending add `PendingHealth(id)`: `EffectiveHealth`, the `FitRealToHealth` missing health, `UpdateBleedout` and the torture log line. Rule: new code that changes health under `g_lock` calls `ChangeHealth`, never the engine directly, and any health read inside the lock adds `PendingHealth`.

Health *reads* stay under the lock (decided 2026-11-27, review checkpoint 02). A value read before `g_lock` goes stale while the thread waits: another thread holding the lock queues a `HealthBatch` loss that lands after its unlock, before the waiting thread gets the lock. `ConvertHealth` would then see fake excess health and heal torture points that should stay. The reads under the lock are plain actor-value reads (`GetActorValue`, `GetPermanentActorValue`, `GetActorValueModifier`, `IsInFaction`). No freeze has been traced to them, and every engine *action* under the lock is deferred (`ChangeHealth`, `SendBleedout` and `Classifier::StopFighting` run as SKSE tasks). Do not snapshot health before the lock.

## Fortify Health is not healing and not torture room (2026-11-05, needs in-game verification)

The KB logged 580/550: current health includes temporary buffs, but the permanent max does not include them. `ConvertHealth` used `health - WoundedLevel` as its healing excess, so a Courage / Fortify Health buff did two things:
- It erased real points while that health was still missing.
- With torture wounds, it was taken back as regen on every sync. That deepened the damage modifier, and when the buff ended the actor could drop below the torture floor.

`EffectiveHealth = min(health, max - damage modifier) + pending` is now used for the excess and for `TakeHealth`'s floor check. It ignores buffs above the permanent max, and debuffs still count.

## A buff ending on an actor already missing health (2026-11-05, needs in-game verification)

The 2026-10-18 shrink test (reported loss larger than the Health `kDamage` modifier) only works on a near-unhurt actor. When the modifier already holds at least the buff's size, an ending Courage looks exactly like damage inside `HandleHealthDamage` (the hook runs after the change, so there is no "before" to compare), and the loss could land as a `generic` wound. Fix: `Classifier::EffectSink` (`TESActiveEffectApplyRemoveEvent`).
- The apply event queues an SKSE task. The task finds the effect by `usUniqueID` with `VisitEffects` and records it in `g_buffEffects` when it is a max-health buff: Health primary AV, not detrimental, magnitude > 0, and either PeakValueModifier or a Recover-flagged ValueModifier / DualValueModifier.
- The task exists because the event can arrive inside the engine's effect update, where walking the effect list crashes (see the `g_torture` comment in `Classifier.cpp`).
- The removal event only checks the record, then calls `NoteBuffChange` and writes `[buff] effect <id> ended on <actor>: max health buff ...` (info).
- Either order works. If the mark comes first, `BuffChange`'s 1 s window passes the loss through. If it comes just after, `ResolveUncaused` drops the held chunk (`RecentBuffChange(kUncausedHold + 1)`).
- Not covered: buffs already running when a save loads (the record is not saved) and the gap between applying and the recording task (one frame). The shrink test still covers near-unhurt actors there.

## The sync loop runs for loaded actors only (2026-11-05)

`TrackedCount` used to count every `g_actors` entry, but `SyncHealth` skips actors without 3D, so one wounded NPC left in another cell kept `Main.OnUpdate` running at 5 Hz forever and stayed in the co-save. Now:
- `TrackedCount` counts loaded actors, plus `g_events`, `g_hits` and `g_uncaused`. Keep `g_events` in it: held heal starts need the loop.
- `SyncHealth` advances game-time healing on unloaded entries and erases the healed or dead ones silently.
- `InjuryEngine`'s `LoadSink` (`TESObjectLoadedEvent`) calls `NotifyPapyrus` when a tracked actor's 3D loads, which restarts the loop.

## MO2 can load the release copy instead of this folder (2026-11-06)

The MO2 profile `SkyrimNet SexLab` (`C:\Skyrim\dev\profiles\SkyrimNet SexLab\modlist.txt`) lists two copies of the mod: `+Injury Engine` (an installed release, folder `C:\Skyrim\dev\mods\Injury Engine`, DLL from 2026-10-26) and `-Injury_Engine` (this repo). With the release enabled and the repo disabled, every game run tests the old build and none of the fixes, while the repo's DLL and `.pex` look deployed.
- Check it in `Injury_Engine.log` before reading any test result: the init lines must match the current source (2026-11-06: `Classifier: hit, combat and active effect event sinks registered` and `InjuryEngine: death and object load event sinks registered`). The old build prints `hit and combat event sinks` / `death event sink`.
- Keep only one of the two enabled. Changing the profile is a load-order edit, so ask the user first (AGENTS.md).

## Heal session writes find the session again; each session keeps its own event method (2026-11-06)

- `HealSend` calls `PairVisible`, `ClaimNarration` and `HealMapText`, which all yield. Another thread can add or remove `hs_*` entries in the meantime, so each StorageUtil write goes through `HealFind(target)` again. A stale index would write into another actor's session.
- The method leg of the `healing_<method>_<caster>_to_<target>` id used to be one script variable for every session, so an `again` event could carry the last healed actor's method. It is now the list `hs_meth`, set by `HealOpen` / `HealRefresh`.

## Torture_Target: one action per speaker, lent whips come back on load (2026-11-06)

(`Torture_Target` was retired 2026-11-28: a short torture is now `SpeakerTorturesTarget` with `hits: few` in a torture slot. `action_start` is only read for old saves; the lent-whip rule below still holds for the slots.)

- `injury_engine.action_start` on the speaker ignores a second `Torture_Target` while the first is under 60 real seconds old. Two actions on one speaker used to share the whip, the in-action flag and the re-equip.
- A whip the action lent is marked (`whip_lent`, `whip_previous`, quest list `whip_lent_actors`). A later action reuses it instead of treating it as the speaker's own, and `Actions.ReturnLentWhips` (every load, from `Setup`) takes it back from a speaker whose action is no longer running.

## Fight reaction and handled marks look at the attacker (2026-11-06)

- `Classifier::IsTortureAttacker` (the `GetFactionFightReaction` hook) is false whenever either hand holds a real weapon. The hook does not know which hand struck, so whip + sword could turn a sword hit into an ally hit. Such a lash is calmed after the fact by the `CombatSink` instead.
- `ProcessHitData`'s handled mark stores the attacker. `TakeHandled` uses it only for the same attacker (a null attacker on either side still matches), so another attacker's hit in the 100 ms window is no longer restored in full.

## Instant heals land inside AddTarget (2026-11-07)

- A fire-and-forget restore-health effect with no duration (werewolf `FeedBoost`, cast by vanilla `PlayerWerewolfChangeScript.Feed()` on the player) may already have healed the actor when `MagicTarget::AddTarget` returns. Anything that needs the health from before the heal ("was the actor hurt?") must read it before the original call. The hook passes `hurt` (Health `kDamage` modifier below -0.5) to `NoteHealingSource`.
- Feeding counts only as a self-heal in a `heal_feed.races` beast race. Mods that heal with `RestoreActorValue` (Devour may do this) apply no magic effect, so their feeding is not seen and the heal is silent, like passive regeneration.

## Race groups: 16 parts, thread group, critters (2026-11-07, loading and race mapping verified in game)

- A body has at most 16 parts: the hit code `fresh*100000000 + source*1000000 + mask*10 + level` and Papyrus `MaskOf` = `(code % 1000000) / 10` leave a 16-bit mask. More parts need a new code (and Papyrus changes).
- `InjuryConfig` lookups read a thread-local group. A new `InjuryEngine` entry point must take a `GroupScope` for its actor (`GroupFor` locks `g_lock`: call it before taking the lock, never under it); otherwise it reads humanoid's body and text.
- Race EditorIDs are kept in memory (`TESRace::formEditorID`), actor base EditorIDs are not: `races.json` `actors` use file + form.
- Critters (butterflies, moths, dragonflies, torchbugs, salmon) are activators, not actors: nothing to map.
- Durnehviir shares `DLC1UndeadDragonRace` (Dawnguard.esm 0x0117DE) with the skeletal dragons (verified by reading Dawnguard.esm: NPC_ `DLC1Durnehviir` 0x0030D8 and `DLC1DurnehviirSummon` 0x00C71A, both RNAM 0x0117DE), so `races.json` gives him `actors` entries for both (group `dragon_undead`).
- Skyrim.esm 0x1052A3 is `UndeadDragonRace` (skeletal dragons), not the living `DragonRace` (0x012E82); the old race_forms entry called it "Dragon Race". Check a race form's EditorID against the ESM or the `race dump:` lines before naming it.
- Reanimated thralls keep their living race's group: an active-effect scan in the damage hook is unsafe (see the effect-list crash), so there is no Reanimate override.
- Before this change every actor used the humanoid body: a Frostbite Spider got "face", "right arm", "penis" and "torn flesh" (checkpoints/groups/logs/2026-11-07-17-07-42/Injury_Engine.log, 16:59:47).
- `races.json` `race_contains` is a substring test: "cat" sent `ccBGSSSE040_GoblinRaceDuplicate` to quadruped, and the `ActorTypeUndead` + `ActorTypeNPC` keyword rule sent `BretonRaceChildVampire` to humanoid_undead (checkpoints/groups/logs/2026-11-07-17-52-18/Injury_Engine.log race dump). Use long texts, give vampire races exact `races` entries, and check the dump after every rule change. UBE (`UBE_AllRace.esp`) copies every playable race as `00UBE_<Race>` / `00UBE_<Race>Vampire`; the vampire copies carry `ActorTypeNPC` + `ActorTypeUndead` + `Vampire` and went to humanoid_undead (draugr text on a vampire player, checkpoints/2026-11-20-ube). Fixed by `race_strip_prefixes` (`00UBE_`) and the keyword rule `Vampire` + `ActorTypeNPC` -> humanoid placed before the undead rule.
- A group's `sexual_parts.json` can cover every source with one `health` and one `torture` block (`MergeSexualText`: `text.<source id>`, else `text.<base>`, else the block of the source's model). Without the file the group's sexual parts fall back to humanoid text and the log warns `group <id> has no sexual_parts.json`.

## Arrows are known by the bow; a bow bash is not an arrow (2026-11-10, unconfirmed in game)

- A bow or crossbow shot's `TESHitEvent.source` is the bow / crossbow WEAP, not the arrow: in the player's verbose log every arrow hit was `classify 00086AC8: hit event form 00013841 -> piercing` (checkpoints/2026-11-10-arrows/logs/2026-11-10-17-52-54/Injury_Engine.log, line 1879 and on). The weapon type is enough to tell shots apart; `arrow.json` claims `Bow` / `Crossbow`.
- Before this change `piercing.json` claimed daggers, bows and crossbows, so arrows were narrated as stabs.
- The real-hit line is built from `session.json` `hit.start` ("hits {target} with {form}") + `inline.start` (" hitting {target}'s {parts}") + the level text, not from `narration.hit.lead`; a source changes the verb with `narration.session.hit.*` (arrow: "shoots {form} into {target}"). Level text must read after both "... hitting X's arm" and "X's arm is struck by ...".
- A bash with the bow sends a hit event with the same bow source. The classify key `bash` (true / false) picks bludgeoning or arrow. Verified in game (2026-11-10): an arrow that hits an actor sends a `TESHitEvent` with `projectile` 0 (only arrows that hit world objects carry the projectile id), and it passes through the melee `ProcessHitData` hook like a swing. So neither "no projectile" nor "seen by the melee hook" means bash: the hit sink uses `TESHitEvent` kBashAttack only, and `ClassifyMelee` takes `HitData::Flag::kBash` / `kTimedBash`.

## Unmatched damage spells fell to the other hand's weapon (2026-11-10)

- Before the vampire change only torture MGEFs (by form) and resist Fire / Frost / Shock effects matched a spell. Any other spell (Vampiric Drain, poison, absorb) returned "no match", and `Classify` went on to the caster's hands: the weapon in the other hand, fists (`bludgeoning` for an NPC in combat, `mauling` for a creature), or `generic`. Player log: Vampiric Drain `06000C2E` (MGEF Skyrim.esm `0x0F5B57`) on a wolf with an Iron Mace (`0x13982`) in the other hand gave 437× `classify 0009F361: attacker 00000014 equipped 00013982 -> bludgeoning` (checkpoints/2026-11-10-vampire/logs/2026-11-10-22-41-18/Injury_Engine.log, lines 394–449 and on).
- Now an unmatched Health damage effect is `generic`, and value-modifier ticks are classified by their own effect (`Classifier::MagicScope`, set in the `ModifyEffectActorValue` hook around the original call, honoured first by `Classify`). Assumes HandleHealthDamage runs nested inside that call, as `BuffScope` does.
- Absorb Health is an archetype (`EffectArchetypes::ArchetypeID::kAbsorb` = 4), not an MGEF flag. `AbsorbEffect` has its own vtable (it inherits `ModifyActorValue` 0x20 without overriding it), so the plain ValueModifierEffect vtable hook does not see absorb ticks; it is hooked separately. Whether AbsorbEffect's target tick goes through 0x20 is unverified: check for `classify ...: effect tick by ... -> draining` lines.
- The Vampire Lord race `DLC1VampireBeastRace` has no `ActorTypeNPC`, so its fists matched `mauling` (`npc: false`); `clawing` claims it by race EditorID (`attacker_races`, read with `GetFormEditorID`, which races keep at runtime).

## Essential NPCs get no killing-blow narration (2026-11-26)

- An essential NPC (Lucan Valerius in Riverwood, many named townsfolk) drops into bleedout below 0 health and sends no `TESDeathEvent`, so `DeathSink` never runs and no death line (and no `death.soil` line) is narrated. Health keeps going negative (`damage ... victim already at -30.0 health, ignored`) and the actor is later healed and forgotten.
- Seen while testing the "Bowels empty at death" setting: at 100% the only actor who went down was Lucan (checkpoints/2026-11-25-empty-bowels/logs/2026-11-26-08-04-33/Injury_Engine.log, lines 715-3701), so the setting looked broken. Test killing-blow text on bandits or other non-essential actors.

## Running tortures: package overrides and spell strikes (2026-11-27)

`Injury_Engine_TortureSlot` holds the torturer with a Wait package override (`ActorUtil`, 0x827) and an NPC victim with Wait + StopMovement (0x828). **Never call the latent `Actor.PathToReference` inside the repeating slot tick:** in game (2026-11-28, follower Nia, victim out of whip reach) the slot lifted the hold override, `EvaluatePackage` gave the follower her own package back (she sheathed the lent whip and sandboxed), and `PathToReference` neither moved her nor returned, so `Tick` blocked forever with no trace (`ticking` stayed True). Now the hold is on only within `StrikeReach`; farther, the tick lifts it, calls `Actions.Approach` (`KeepOffsetFromActor`, a non-latent movement override, not saved, cleared by `ClearKeepOffsetFromActor`) and returns; the next tick checks again. `Torture_Target` uses `Actions.WalkTo` (Approach + 0.25 s poll, 10 s). **Unverified:** that `KeepOffsetFromActor` moves a follower whose follow package is running (fallback: a Travel / Follow package to a linked ref via `ActorUtil`). Since 2026-11-28 every strike is a real attack animation (`Actions.StrikeOnce`). Slap (Diary of Mine `DOMSlap` equipped) and punch (empty hands) send `attackStart` and rely on the swing's real hit, which the DLL classifies as torture. A scripted `Main.Torture` on top would count twice, so a miss lands nothing. Fire / frost / shock equip the Torture spell in the right hand and send `BeginCastRight`, with `InterruptCast` after 1.2 s; the hooks land the ticks with the real caster. NPCs re-equip their own weapons on their own, so `EnsureArmed` runs before every strike. **Unverified in game:** whether the walk works with the override lifted; whether `attackStart` on an out-of-combat NPC lands a real hit on the victim at 70 units; whether `BeginCastRight` makes an NPC fire its equipped spell (fallback: keep the animation and add `spell.Cast(torturer, victim)` inside the window). The YAML gates use `is_in_faction` with the faction EditorIDs, as SkyrimNet DOM does; unverified that SkyrimNet resolves EditorIDs of ESL-flagged records.

**Visible strikes (2026-11-28, Nia whipping Coralyn within reach):** (1) A Wait override without the PACK flag `WeaponDrawn` lets the AI sheathe between strikes (no unequip event; it looks like the whip was put away). 0x827 now has `WeaponDrawn`. (2) An `attackStart` sent while the draw animation still plays is dropped. A fixed `Wait(0.6)` after `DrawWeapon` was too short, so `StrikeOnce` polls `IsWeaponDrawn` and then waits 0.3 s more (`DrawAndWait`). (3) A scripted hit on a timer (`Wait(0.45)` then `Main.Lash`) plays and narrates even when no swing happens. The whip lash now waits for the `HitFrame` animation event (`RegisterForAnimationEvent` on the Actions quest; the timeout is traced). (4) Papyrus `Utility.Wait` can stretch to 10+ s in a heavy load order (14 s seen between two strikes, with XPMSE `fnis_aa` error spam on every equip). Never rely on short waits for timing, and re-check that a strike is still wanted (`injury_engine.in_action`) after every wait: a Stop came in mid-strike and the late lash still landed. Retest 08:53 (logs `checkpoints/2026-11-27-torture-panel/logs/2026-11-28-09-01-42/`): `HitFrame` does reach the quest script for an NPC whip swing (only the first two strikes, right after a draw, timed out). (5) The "equip, unequip, equip" seen at the start was a draw in `ArmTorture` before the walk: the approach lifted the hold package, the follower package sheathed, and the first strike drew again. Superseded by (8): keep the hold package (`WeaponDrawn`) on during the walk instead, and once striking, walk back only well beyond reach (hysteresis, `LeaveReach` 1.5 x): swings and the victim's flinch drift the distance (1.5 m to 2.25 m seen with a 1.7 m whip reach). (6) Pace strikes on the `attackStop` animation event, not a fixed gap: an `attackStart` mid-swing is dropped, and a fixed gap is either too short or too slow. (7) `Debug.SendAnimationEvent(npc, "BeginCastRight")` never fires the NPC's equipped spell (09:12 test: no torture tick at all in `Injury_Engine.log`); the DLL casts with `CastSpellImmediate` and drains Magicka itself. (8) Papyrus overhead between swings (`Main.Lash`, return, trace, `RegisterForSingleUpdate`, `EnsureArmed`, `DrawAndWait`) stretched a ~1 s swing to 1.5–3 s per strike in this load order; the next `attackStart` now goes out from a C++ `BSAnimationGraphEvent` sink on `attackStop` (`StrikeChain.cpp`), the lash goes back to Papyrus through a queue + mod event. (9) Stuck walks: `KeepOffsetFromActor` can stall short of the target (3.7 m for 14 s). Practice in SexLab / OStim / follower frameworks: judge "stuck" by lack of progress, not total time, and `MoveTo` with an offset (it lands on the ground, no navmesh test); never move the player. (10) Retest 09:33 (logs `checkpoints/2026-11-27-torture-panel/logs/2026-11-28-09-49-00/`): `KeepOffsetFromActor` to a point in front of the victim (`offsetY` > 0 in the target's frame) makes a torturer coming from behind circle the victim, and a follow radius of 0.4 x reach let it stop exactly at the reach edge (1.01 m against a 1.00 m reach) until the stuck teleport. Aim at a point on the line from the victim toward the torturer (`GetHeadingAngle`), well inside reach, and re-apply it every poll. (11) Every whip / slap / punch hit pushes the victim back ~0.1 m (0.6 m to 1.5 m over 8 swings); hits stop connecting beyond ~1.2 m between centers, so a 1.5 x reach hysteresis meant 10+ s of swings at air. The chain checks the distance before each swing and the torturer steps in. (12) `MagicCaster::CastSpellImmediate` of a concentration spell (the Flames copy) from an NPC's right-hand caster, repeated every 0.25 s, landed no effect at all at 2.1 m (no `AddTarget` from the caster in 20 s); the chain applies the torture directly while no real tick arrives. (13) A torture punch on a follower victim made it start combat on every hit (calmed at once), and no `GetFactionFightReaction` call was logged at all for those hits: the Simple Offence Suppression call site is not on this path for that victim (not investigated yet). The slot now ends a torture only after 2 s of combat in a row. (14) Retest 09:59 (logs `checkpoints/2026-11-27-torture-panel/logs/2026-11-28-10-22-10/`): the strike chain's positions show the *torturer* moves back 20–40 units on each whip swing (the victim moved ~25 units in two minutes), and the slap moves the victim instead. A `KeepOffsetFromActor` step-in of 0.2–0.6 m still walks a semicircle / back-and-forth (AI pathing turns the body to walk a short distance). Short corrections are now a straight `Actor::SetPosition` glide from the chain (every frame while gliding, 140 units/s, facing the victim) up to 2 x reach; `KeepOffsetFromActor` only for real walks. (15) `CastSpellImmediate` from an actor's right-hand caster aims along the caster's heading from the hand node, not at the target argument, so with the body facing the victim's center the beam passed beside it. Launch the projectile directly (`Projectile::LaunchData` with the hand's magic node as origin, pitch / heading to the victim's `NPC Spine2 [Spn2]`; pitch positive = down).

## Diary of Mine slaves may not hold weapons (2026-11-28)

- DOM's `DOM_Actor.OnObjectEquipped` (`PAH Diary Of Mine/Scripts/Source/DOM_Actor.psc` ~4997) takes back any weapon equipped on a slave whose `mind.should_hold_weapons` is false (`EquipItemWearable(..., should_hold_weapons = false)`). The only exception is `is_training` with a DOM / Zaz punishment weapon. Only slaves are restricted (`DOM_Mind.psc` ~1101); their permission is FACT `DOMShouldHoldWeapons` (DiaryOfMine.esm 0x88C6D9), and a slave is in `DOMPlayerSlaveFaction` (0x56C505, `DOM_API.IsDOMSlave`).
- Seen in game: Coralyn (DOM slave) whipping Nia through `Torture_Target`. `EnsureArmed` equipped the lent padded whip on every strike, DOM unequipped it (`DOM_Actor: Coralyn: RegisterForOrder event=ApplyEquipmentEffects` after each equip), no swing played, and the lash fell back to `no HitFrame ... lashing anyway` from 2.7 m away (checkpoints/2026-11-27-torture-panel/logs/2026-11-28-17-33-25/Papyrus.0.log, lines 1388-1633).
- Rule: don't equip weapons on such a slave. `Actions.WeaponsForbidden` and `TortureMethods.cpp` `ReadMask` drop whip and slap for them. Any other mod that manages NPC outfits can cause the same loop.
- Granting the permission (panel "Allow weapons", `Injury_Engine_DOM.AllowWeapons`): set `DOM_Mind.should_hold_weapons = true` through `DOM_API.GetDOMActor(a).mind`, the way DOM's MCM does. Adding `DOMShouldHoldWeapons` alone is not enough: DOM_Mind caches the flag (read from the faction only at init) and `OnObjectEquipped` reads the cache. DOM types live only in `Injury_Engine_DOM.psc`, compiled against stubs in `Headers_Source/DOM/` (header dir only, never shipped), and it is called only after `GetModByName("DiaryOfMine.esm")` (inside `WeaponsForbidden`).

## Cower idle on a torture victim (2026-11-28)

- Vanilla loose cower loop: Skyrim.esm IDLE `IdleCoweringLoose` 0x0EFC68, anim event `IdleCowering`, no conditions
  (`0_Master.hkx`). `IdleCowerEnter` 0xEF94C / `IdleCowerEnterInstant` 0xEF94B have conditions; `IdleCowerExit` 0xEF94D
  sends `IdleChairExitStart`. Leave the loop with `IdleForceDefaultState`.
- A hit stagger, a package idle (the Wait override plays idles) or getting up from bleedout ends the loop, so the
  torture re-sends it every 3 s (`Actions.KeepCowering`), never while the victim bleeds out.
- Seen in game: without a hold, a `Torture_Target` victim kept sandboxing away (Nia, 2.4 m then 4 m), and the Papyrus
  one-`attackStart`-per-strike path got no `attackStop` for punches (no swing). `Torture_Target` then held the victim and
  struck through the DLL chain with `maxSwings`; since 2026-11-28 a short torture is a slot with `max_swings` (hits
  few). `SwingCount` reads 0 once a chain has ended, so the slot keeps the last count it saw (`chain_swings`).

## Whip drift and missed swings (2026-11-29)

- Each whip swing pushes the torturer back a little. With the glide stop at 70 units the distance crept from 0.97 m
  to 1.26 m in about five swings; at 1.26 m (under the 95-unit chain reach, so no glide) every swing missed: no
  `hit event` in Injury_Engine.log and no HitFrame lash either
  (checkpoints/2026-11-27-torture-panel/logs/2026-11-29-08-43-32/Injury_Engine.log lines 743-792,
  Papyrus.0.log 2406-2422). The victim was in Diary of Mine's `cover_self` gesture (Papyrus.0.log 2272).
- A reach check alone can't see this: the chain now counts swings that end without a real hit (`NoteMeleeHit` from
  the `TESHitEvent` sink) and glides in closer after two. HitFrame is not proof of a hit; a `TESHitEvent` with the
  torturer as cause is.
- `Actor::SetLooking` (SetRotationX) pitches an NPC; whether vanilla melee hit detection honours the pitch is not
  verified. Distance is the lever that is known to work.
- Diary of Mine's covering poses are anim events from its own behaviour files (`DOM_Animator.GetCoveringPose`, list
  `DOMIdleFemaleCovering` / `DOMIdleMaleCovering` in `SKSE/Plugins/StorageUtilData/Diary Of Mine/Animations.json`);
  the defaults `DOMZaZCoverSelfF` / `DOMZaZCoverSelfM` exist whenever DOM is installed. Send them only when
  DiaryOfMine.esm is loaded.
- 2026-12-12 (checkpoints/2026-12-12-never-started/logs/2026-12-12-14-16-40): the drift came back with the pitch fix
  in place. Whip contact (`hit event ... whip:true`) came at 0.75–1.17 m. Sven drifted to 1.265 m (under the 95-unit
  reach) and 11 swings in a row passed over the ducking Nina. Counting a HitFrame as a hit had disabled the miss
  step in for the whip. Now only contact counts, and `kDriftSlack` (15) glides the torturer back in before a
  swing. Pitch is not the lever here; distance is.
- The whip ENCH lands on whoever the whip touches. During a slot torture, `LashEffect` now ignores it
  (`Torture.IsTorturing(caster)`), and the HitFrame lash covers the victim. Before that, a stale `in_action` stamp
  (the Papyrus slot tick lags several seconds under load) made `LashEffect` *unset* the flag. `OnLashQueue` then
  dropped every later HitFrame lash, and bystanders got wounds from contact.

## Precision decides melee hits (2026-11-29)

Notes: [notes/precision/README.md](notes/precision/README.md).

- With Precision (ersh1) installed, a melee hit lands only where the swing's capsule touches the victim's ragdoll.
  While the swing has a Precision collision, vanilla hit detection is off, so a swing that passes over a cowering
  or covering victim lands nothing.
- Precision hits still end in vanilla `DealDamage` (SE 37673 / AE 38627), so the `ProcessHitData` hook, the hit sink
  and `NoteMeleeHit` keep working.
- Precision pitches NPC swings (graph float `Collision_PitchMult`, degrees, negative = down) only toward a
  `currentCombatTarget`. Torturers are out of combat and swing level; `SetLooking` does not feed that variable.
- `bNoPlayerTeammateAttackCollision` (on by default) drops every player ↔ teammate and teammate ↔ teammate contact,
  in or out of combat. Torture between followers can't land melee hits under Precision.
- Never `ToggleDisableActor` a victim through Precision's API: its character controller does not become hittable
  (only ragdoll-less actors such as wisps are), so the victim becomes unhittable.

## Precision: our own pitch, missed-swing landing, struck body part (2026-11-29)

- `Collision_PitchMult` is ours to write during an out-of-combat swing: Precision only overwrites it toward a combat
  target and resets it to 0 when the attack ends. `StrikeChain::AimPrecision` writes it on `attackStart` and again
  on every walk tick while the swing is open; `GetGraphVariableFloat` false = no Precision behavior patch, skip.
- The pre-hit callback runs right before `DealDamage` in the same stack, so a part stashed per (victim, attacker) is
  read by `ProcessHitData` / `HandleHealthDamage` within 100 ms; whip lashes come later (ENCH or `HitFrame`), 0.5 s.
- `REX::W32::GetModuleHandle` is the wide call in our CommonLib: Precision's header needs `GetModuleHandleW(L"...")`.
- Part graph: a part with no `links` entry never receives a spill; `LoadLinks` warns. Lungs are never linked.

## Accurate Projectile Collision: projectiles hit Precision ragdolls (2026-11-29)

Notes: [notes/SkyrimSE_AccurateProjectileCollision/README.md](notes/SkyrimSE_AccurateProjectileCollision/README.md).

- APC only registers two Precision V4 callbacks: projectile / spell / cone layers collide with Precision's Body
  (ragdoll clone) layer, and stop colliding with the capsule of a Precision-active actor (within 4000 units of the
  player, not ragdoll-less). Hits stay fully vanilla: no Precision hit callback fires for a projectile, so a
  Precision `PreHitCallback` never gives a projectile's bone. Use the projectile's `AddImpact` / `ImpactData`.
- Cone layer trap: `kConeProjectile` is added to the Body layer under `bEnableArrow` but cut from the capsule under
  `bEnableSpell`; arrows off + spells on = cone projectiles hit nothing near the player.
- Torture spells cast by the strike chain aim at `NPC Spine2 [Spn2]`: a body part taken from the impact would put
  every fire / frost / shock torture on the torso, so those keep their `part_weights` roll. A free cast (the player
  aiming Torture Frostbite at the head) must use the impact: the roll narrated a head shot as the left arm / ass hole
  (2026-11-29). `NoteImpact` tells them apart with `StrikeChain::IsStriking(shooter)`.
- Implemented (2026-11-29, untested): `Projectile::AddImpact` is vfunc 0xBD on SE / AE (CommonLib marks it
  `SKYRIM_REL_VR_VIRTUAL`, so the VR index differs: not hooked on VR). Hook it on each projectile class vtable [0]
  (arrow, missile, flame, cone, beam); it also runs for walls and the ground, so check for an actor first. Spell
  damage has no `HitData`: the part is kept for 1 s after the last impact and every Health tick in that window uses
  it. APC is enabled in the `SkyrimNet SexLab` MO2 profile.
- **`AddImpact` returns `ImpactData*`, though CommonLib declares it `void`.** The caller (AE 44204) writes
  `impact->unk48 = 1` through the return value. A `void` thunk drops RAX and the game crashes at
  `mov byte ptr [r13+0x48], 0x01` with a garbage r13, and our DLL is not on the stack (crash 2026-11-29, an arrow
  into an NPC's head). The thunk must return the original's pointer. When hooking any CommonLib `void` vfunc, check
  what the caller does with RAX.
- **Arrows are weapon hits, not projectile hits, in `HandleHealthDamage`.** A bow / crossbow shot passes the
  melee `ProcessHitData` hook with the bow's `HitData`, and `Classify` reports `physicalMelee` true. Reading the
  projectile part only for non-melee hits sent every arrow to a random part (2026-11-29: impact `NPC Head` -> face,
  narrated left arm). The weapon path falls back to the projectile stash when Precision's melee stash is empty.
- **`steady_clock` windows count paused time.** A spell's ticks stop while a menu pauses the game and resume
  afterwards, but a wall-clock window kept running: a free Torture Frostbite paused for ~3 s lost its 3 s impact
  part and the rest of its ticks landed on random parts (2026-11-29). Windows that span game ticks use seconds of
  running play: `Calendar::GetCurrentGameTime() * 86400 / GetTimescale()` (`PrecisionBridge::GameSeconds`; float
  game days are precise to ~0.07 real s at timescale 20, enough for second-scale windows). Sub-second windows
  inside one hit (melee stash) stay on `steady_clock`.
- **.NET Script Framework hooks can't be chained with `write_call`.** NSF (and its plugins: Requiem setups use
  newrite / meh321 ones) hooks a call site with its own `E8` to a stub in anonymous memory, and the stub finds its
  hook by the return address on the stack. A `write_call` over it passes a `0xE8` check, saves the stub as "the
  original", and our thunk's call into it hands NSF a return address inside `Injury_Engine.dll`: NSF throws
  `Trying to invoke missing hook (<our address>)` (crash 2026-11-29, 0.2.3, RVA 0x44B04 = right after
  `call [ProcessHitData::func]`; the "Currently executing .NET event" line is only the last NSF event). Before a
  call-site hook, `CallSiteChainable` (`Hooks.cpp`) follows the call through `FF 25 abs64` / `E9` jumps: the game or
  another DLL (an SKSE plugin's trampoline) = chain; anonymous code or a NetScriptFramework module = skip with a
  warning and use the fallback. vfunc hooks are not affected (no return-address lookup).

## A mod event cannot add text to the narration it reports (2026-11-30)

- `Injury_Engine_Torture` is async: SkyrimNet_DOM's `OnInjuryTorture` ran in the same second as `SceneSend: Start`, and its punishment reason (`ApplyTortureReason`) came 2 s later, after the slave already answered "whatever I did". A listener cannot reliably beat the start line.
- Fix: the narration reason contract (StorageUtil on the victim, docs/developers/papyrus.md). The provider marks likely victims ahead of time (`narration_reason_expected`, DOM refreshes it every 2 s per slave) so the start line waits up to 1.5 s for a decision, and `narration_reason_wait` keeps it waiting while the player picks a reason.
- Text appended to narration must use names, not pronouns (DOM's own `dom_torture_punish` event says "she"; the appended sentence uses `TortureReasonSentence`).

## StorageUtil writes from two Papyrus threads are not atomic (2026-11-30)

- SkyrimNet_DOM's `NarrationReasonPending` wrote the provisional (random) reason first and the `narration_reason_wait` deadline in a later call. A `SceneTick` reading in between saw a fresh reason with no wait, took it as decided, and sent the start line with "unauthorized orgasm" while the player was still picking "crying" (Papyrus.0.log 09:57:48, `start hold for narration reason:0` before `OpenTortureReasonList`).
- Rule: when several keys form one state, write the gate key (`_wait`) before the data it gates, and never unset it on the way.
- Also: `ReasonHeld` compared the deadline with the tick's `now`, taken before the loop's yields; a deadline of now + 30 s set after that stamp read as more than `REASON_WAIT_MAX` ahead. It now reads the clock itself, with 1 s slack.

## Torture bleedout recovers through regen; real points count toward the line (2026-12-12)

Log-proven (checkpoint `2026-12-07-bleed-out`, logs `2026-12-12-0728`): health regen keeps running during the graph-only torture bleedout, and `ConvertHealth` turns the regen excess into healed torture points, so a torture-only collapse stands up once health passes `bleedout_below` (15%): 46 s at the old 10% `regen_rate`. Real points also hold health down (`WoundedLevel`) and never heal by game time, so torture 36 + real 65 put an actor back under the line; only healing magic / potions / food raise it then. `regen_rate` now defaults to 75 (torture heals at three quarters of the game's own passive speed; at 10 a full collapse took ~20 real minutes to clear, at 100 a whipping cleared in ~4 minutes, which was too fast (2026-12-12), and `hours_per_point` went 1.0 → 1.33 at the same time). A saved dashboard value overrides the default. The overlay's red segment is all real damage (`real`), not only real damage that replaced torture: a mace on an untortured part (Precision head hits) replaced almost nothing, so the old segment stayed a sliver.

## A scene's package beats ActorUtil package overrides (2026-12-12)

Log-proven (checkpoint `2026-12-12-never-started`, logs `2026-12-12-09-26-08`): Sven (Riverwood) ordered to whip Coralyn kept running package `000FB904` of scene `SF_BardSongsInstrumentalDrum_00107512`, even with the torture hold 0x827 added at priority 100 and `EvaluatePackage` called again. Symptoms: the torturer sheathes between swings (`weaponSheathe` / `WeapEquip_Out` graph events), every swing ends 0.2–0.6 s after `attackStart` with no `HitFrame`, and he walks off. Re-applying the override does nothing while the scene runs. Fix: `Scene.Stop()` on the actor's `GetCurrentScene()`, then `EvaluatePackage` (`TortureSlot.StopScenes`, every tick, since the bard quest restarts its songs). Followers are rarely in scenes, which is why tortures by Nia worked.

Stopping a bard's scene is not enough (logs `2026-12-12-13-49-18`): every bard song scene's end fragment calls `BardSongsScript.PlaySong(Bard, ChangeSettings = False)`, which starts the next song unless `StopSong` is True. A stop therefore starts another song (lute, flute, drum, drinking song every 2–3 s). Each one sheathed Sven, and each redraw with empty hands for punching auto-equipped his knife, which `EnsureArmed` took away again: a visible knife / fists loop. The switch is `BardSongsScript.StopAllSongs()` (sets `StopSong`; vanilla's "stop playing" dialogue `TIF__0005585A` uses it): `StopScene` calls it when the actor is in one of the BardSongs quest's bard aliases (`Quest.GetQuest("BardSongs")`), and `Finish` resumes with `PlaySongRequest(bard)`. Not on a `restart` (method switch, logs `2026-12-12-13-57-33`): resuming there made Sven start a drinking song and a flute song before the new `Begin` stopped them, sheathing in between; the slot carries the bard to its next `Begin` (`restart_bard`), which calls `StopAllSongs` at once.

### A glide toward a 3D distance never arrives

Log-proven (logs `2026-12-12-13-57-33`): the strike chain's step in glided Sven x / y only by `d - stepTo`, where `d` is the 3D distance. With any height difference (or float rounding) the distance only creeps toward the stop and never reaches it, so `closing` never cleared and the worker, which does not re-swing while closing, froze the chain after one lash (Papyrus `swings:5 distance:0.571429m` for 20 s). `Close` now counts as arrived within `kArriveSlack` (3 units) and gives up after `kGlideMax` (1.5 s). The step in was triggered because whip swings never counted as hits (only `NoteMeleeHit` set `swingHit`); a whip `HitFrame` now counts.

## A slot tick outlives a Finish on another thread (2026-12-12)

Log-proven (logs `2026-12-12-14-11-11`): the panel switched Sven from punch to whip (`Finish("restart")` then `Begin` on the same slot, on the panel's Papyrus thread) while the slot's own `OnUpdate` tick had yielded inside a native call. The tick then went on with its locals (`target` = Nina, `src` = punching) and called `StartStrikes` one second after `stop after 14 swings` ([Injury_Engine.log:769](checkpoints/2026-12-12-never-started/logs/2026-12-12-14-11-11/Injury_Engine.log#L769)). The new Begin had just lent the whip, so that chain whipped Nina 4 times until the new run's first in-reach tick replaced the chain with Coralyn. An `active` check alone is not enough, since `Begin` sets `active` again: `run_id` counts `Begin` calls and `Tick` stops (`Stale`) before walking or striking when it changed or `active` dropped.

## Disarm mid-swing: the open attack lands with the restored weapon (2026-12-12)

Log-proven (14:28 session; its live logs were overwritten by the 14:31 restart before a snapshot, see checkpoints/2026-12-12-never-started/checkpoint-07.md; the 14:34 snapshot `2026-12-12-14-37-13` shows the same swing sent in the same second as the stop, Injury_Engine.log 1237-1239): the strike chain sent swing 32 and `StopStrikes` ran in the same second; `TortureSlot.Finish` then took the lent whip back and re-equipped Sven's Iron Dagger (0x1397E) while that swing was still in the air. `SheatheWeapon` does nothing mid-attack. The swing landed twice: unarmed on bystander Alvor (classified torture `punching`) and with the dagger on Nina (real `piercing`, hostile, no torture calm), and the game's combat AI kept stabbing Nina for 11 s with no chain running. Never swap an actor's weapons while `ActorState::GetAttackState()` is not `kNone`: `Finish` waits on native `IsSwinging` (up to 2 s) before `DisarmTorture`, and stops a torturer / victim fight afterwards.
