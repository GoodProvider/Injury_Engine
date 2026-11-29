# Changelog

## Unreleased

Not yet verified in game.

### Body parts
- Part graph: body.json `links` (two-way) for every shipped group and `side` per part (default from a `left ` / `right ` name). A full part spills to the nearest open linked part, at equal distance the attack's side first, for real damage (`SpillPart`) and torture (`TortureHit` aims at any reached part, `NearestOpen`). Groups without `links` keep the random spill. Verbose `spill ...: X full -> Y`.
- Precision body parts (`PrecisionBridge.cpp`, vendored `PrecisionAPI.h`): a pre-hit callback maps the struck bone to a part through body.json part `nodes` / `facing` / `node_share` (humanoid family) and the hit lands there (`OnDamage(..., preferredPart)`, `Hit` for whip lashes). Verbose `precision hit ...: node '...' -> part ...`.
- Projectile body parts (with Precision + Accurate Projectile Collision): a `Projectile::AddImpact` hook (vfunc 0xBD on the arrow, missile, flame, cone and beam projectile vtables; not VR) maps the struck bone clone to a part (`PartForNode`, front / back from the travel direction) and stashes it per (victim, shooter); `HandleHealthDamage` gives it to arrows and real spell ticks for 1 s after the last impact (`PrecisionBridge::TakeProjectilePart`, not used up, so a concentration spell keeps its part). Torture spells from a running torture are skipped (the strike chain aims at Spine2); a free cast of a Torture spell (the player aiming Torture Frostbite) lands every tick on its impact part, spilling to the nearest open part when full. Verbose `projectile impact ...: node '...' -> part ...`, or `capsule / no part` without APC. The thunk returns the original's `ImpactData*` (CommonLib declares it `void`; a dropped return crashed the game on an arrow hit).
- body.json part key `within` (the larger part a small part sits on; always linked): a full part spills to its own small parts before any other part at the same distance (back -> nipples / pussy / penis / ass hole, face -> lips), real and torture (`NearestOpen`). Set on every sexual part of humanoid, humanoid_undead, humanoid_vampire, humanoid_werewolf and insectoid. Verbose spill reason `subpart`.
- Free Torture spell ticks keep their impact part for 3 s after the last impact (`kTortureProjectileAge`; arrows and real spells keep 1 s): the last ticks after a cast ended landed on random parts.
- Fix: after a pause (menu) the remaining ticks of a free Torture spell landed on random parts: the projectile part's age was wall time. It is now seconds of running play (`PrecisionBridge::GameSeconds`, game time over the timescale) for every projectile part.
- Creature `nodes` from a wolf / troll log pass: beast_humanoid takes humanoid's six core lists (trolls use the `NPC ...` skeleton), quadruped maps `Canine_Head` / `Canine_Spine` / `Canine_LBackLeg` / `Canine_RBackLeg` (front legs, tail and non-canine skeletons still unmapped, fall back to `part_weights`).
- Fix: arrows ignored the projectile part and landed on a random part (an arrow in the head was narrated as the left arm). An arrow reaches `HandleHealthDamage` as a weapon hit, which read only Precision's melee stash; it now falls back to the projectile part and uses it up.

### Actions
- Precision: every torture swing writes the graph variable `Collision_PitchMult` toward the victim (chest, pelvis when low; Precision pitches only toward combat targets), repeated while the swing is open and reset on stop (`StrikeChain::AimPrecision`).
- Missed punch / slap swings land directly: from the second swing in a row without a real hit within reach, the swing's torture lands (`LandMissedSwing`: `ClassifyMelee`, `MarkQuiet`, `NoteCalm`, `OnDamage`). Covers crouched victims under Precision and its follower teammate filter. Verbose `swing N missed (streak S), landing ...`.
- Whip misses: the strike chain counts swings that end (`attackStop`) without a real hit on the victim (`StrikeChain::NoteMeleeHit` from the `TESHitEvent` sink); 2 in a row glide the torturer in to a stop 10 units closer each time (down to 40 units). The default glide stop is 55 units (was 70), so the whip's push-back takes longer to drift out of hit range (2026-11-29: lashes stopped at 1.26 m). A low victim (chest node under 0.45 of its height: cowering, covering itself) gets a stop 10 units closer and the torturer is pitched down at its pelvis (`Actor::SetLooking`) before each swing.
- Victim pose: cowering for the first half of the way to the collapse, then (Diary of Mine loaded) DOM's default covering pose `DOMZaZCoverSelfF` / `DOMZaZCoverSelfM` for the second half. New native `Injury_Engine_Engine.TortureProgress` (0 = full health or no torture, 1 = the torture bleedout line); `Actions.VictimPose`, StorageUtil `injury_engine.cower_pose`.
- Fix: a running torture went on after the victim collapsed, and the cower idle stood the downed victim up again. Papyrus `IsBleedingOut()` reads the life state, which the DLL's graph-only torture bleedout never sets; new native `Injury_Engine_Engine.IsDowned` is used by `TortureSlot.StopReason`, `Actions.Cower`, `ReleaseVictim` and `BeginTorture`.
- Running tortures: YAML categories `TortureBegins` (`SpeakerTorturesTarget`, `TargetTorturesSpeaker`) and `TortureStops` (`SpeakerStopsTorturingTarget`, `TargetStopsTorturingSpeaker`), gated on the new factions `Injury_Engine_TorturerFaction` / `Injury_Engine_TorturedFaction`. A torture goes on until stopped, the victim's collapse, death, combat, unload or the time limit (or, with `hits: few`, its last strike).
- SkyrimNet_SexLab TargetMenu option **Torture** (extension panel shipped in this mod: `0800_injury_engine_torture.json`, `PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js`).
- Fix: the torture panel missed a running torture (the menu's torturing actor was not the torturer, no "stop"): `TortureStatus` returned the role as `Torturer` and methods as `Fire` / `Frost` / `Shock` (Papyrus string interning); the panel's `parseStatus` now lowercases every word.
- Torture panel: actors in a running torture are listed greyed out where `BeginTorture` would refuse them ("Coralyn (being tortured)" as torturer, "(torturing)" as tortured) and are never picked by default. `TortureStatus` gains a 6th field, `<form id>:torturing,<form id>:tortured,...` for every running torture (`Actions.BusyList`). Before, the panel offered a tortured actor as torturer and the start was refused (`BeginTorture: busy`).
- Fire / frost / shock methods for NPCs who know the "Torture" spell or vanilla Flames / Frostbite / Sparks (the torture spell is added).
- Short-lived event `torture_order` when the panel's initiator is someone else.
- Only usable methods are offered: native SkyrimNet decorators `injury_engine_torture_methods` / `_hints`, `injury_engine_strike_methods` / `_hints` and `injury_engine_torture_methods_any` / `_hints_any` (`TortureMethods.cpp`, game-thread cache) fill `SpeakerTorturesTarget`, `Torture_Target` and `TargetTorturesSpeaker`; the method prose is the new injury JSON key `action.hint`. The panel lists every method and greys out the unusable ones (`!` prefix in `TortureStatus`). A method that can't be used falls back to the first usable one, not to whip. A refused panel start shows a notification.
- Torture is always a real attack. Offered methods are only those an attack animation carries: whip, slap (Diary of Mine's `DOMSlap`, only when DiaryOfMine.esm is loaded), punch and, for running tortures, fire / frost / shock. Pinch and pull are no longer offered by `Torture_Target`, `TortureBegins` or the panel; they stay injury sources (`External_Torture`, SkyrimNet_SexLab). Shared `Actions.ArmTorture` / `StrikeOnce` / `DisarmTorture`: slap and punch swing (`attackStart`) and the DLL classifies the real hit as torture (no scripted hit); spells are equipped and cast with `BeginCastRight`; the hands are saved and restored (`injury_engine.arm_*`, `armed_actors`, `lent_weapon`). Decorators (`TortureMethods.cpp`) list `whip`, `slap`, `punch`, `fire`, `frost`, `shock`.
- Fix: a running torture stalled before its first strike when the victim was out of reach: the slot's latent `PathToReference` (hold override lifted) never returned on a follower and blocked every later tick. The slot now holds the torturer (Wait override) only within reach and otherwise walks it over with `Actions.Approach` (`KeepOffsetFromActor`, non-latent); `Torture_Target` uses `Actions.WalkTo`. Verbose `tick` / `approaching` traces.
- Running tortures strike continuously until stopped: each `TortureSlot` tick within reach is one `StrikeOnce`, which waits for the swing's `attackStop` animation event (StorageUtil `injury_engine.attack_stop`, 1.5 s timeout), and the next tick follows `STRIKE_GAP` 0.1 s later (spells cast 1.2 s per tick). The torturer walks back only beyond `Actions.LeaveReach` (1.5 x `StrikeReach`) once striking, and `ArmTorture` no longer draws (the first strike draws in reach), so the weapon is not drawn, sheathed on the walk and drawn again. `Torture_Target` waits 0.2 s instead of 0.75 s between strikes. PACK `Injury_Engine_TortureHold` (0x827) gains `WeaponDrawn`, so the torturer no longer sheathes between strikes. Verbose `strike code: took:` trace.
- Fix: whip strikes lashed on a timer with no visible swing. `StrikeOnce` waits for the draw animation to end (`DrawAndWait`) before `attackStart`, and the whip's `Main.Lash` waits for the swing's `HitFrame` animation event (`Actions.OnAnimationEvent`, StorageUtil `injury_engine.hit_frame`; 1.5 s timeout lashes anyway with a `no HitFrame` trace).
- Running tortures strike from the DLL (`StrikeChain.cpp`, natives `StartStrikes` / `StopStrikes` / `IsStriking` / `SwingCount` / `TakeLashes`, mod event `Injury_Engine_Lash` → `Main.OnLashQueue`): the next `attackStart` goes out on the last swing's `attackStop` (graph event sink), a 2 s watchdog re-swings; the Papyrus overhead between swings (1.5–3 s per strike) is gone. `TortureSlot.Tick` supervises every 0.5 s (`CHAIN_POLL`), `STRIKE_GAP` is gone.
- Fix: fire / frost / shock tortures landed nothing (`BeginCastRight` alone never fires an NPC's spell). The DLL holds the beam (`CastSpellImmediate` from the right hand every 0.25 s with the cast pose) and drains Magicka at the spell's cost; out of Magicka the cast stops until Magicka is back to half.
- The torturer draws at once (`ArmTorture`) and the hold package 0x827 (`WeaponDrawn`) stays on for the whole torture, walk included.
- A stuck walk to the victim teleports the torturer in front of it (`Actions.TeleportNear`; no 20 units of progress in 3 s, walk over 10 s, start over 20 m or in another cell); `Actions.WalkTo` (Torture_Target) too.
- Fix (09:33 retest): the torturer circled the victim and stalled just outside reach; the walk now aims straight at the victim (`Actions.Approach`: point on the line toward the torturer at `StandOff` 0.56 x reach, re-aimed every poll; `TeleportNear` lands on the same side). Strike reach is 80 units for whip / slap / punch (measured hit range), 250 for spells; `LeaveReach` is gone.
- Fix: each hit pushed the victim back until every swing missed. `StartStrikes` takes `reach`: above it the chain does not swing, sends mod event `Injury_Engine_Close` (sender = torturer) so `TortureSlot.OnTortureClose` steps in at once, and swings again once back in reach (verbose `strike chain …: out of reach` with both positions).
- Fix: fire / frost / shock still landed nothing (`CastSpellImmediate` of the concentration spell hit nothing). While no real tick from the torturer arrives (`StrikeChain::NoteSpellTick` in the effect hook), the chain applies the torture directly (`OnDamage`, the dual effect's secondary drain) with the effect's shader and hit art on the victim; verbose `direct tick`.
- Fix: a torture punch that made the victim start combat for a moment ended the torture. Only combat lasting 2 s (`COMBAT_GRACE`) ends it now; `OnCombatStateChanged` no longer finishes.
- Fix: a Diary of Mine slave without DOM weapon permission (`DOMPlayerSlaveFaction` 0x56C505 without `DOMShouldHoldWeapons` 0x88C6D9) equipped and unequipped the whip in a loop, because DOM takes the weapon back. Such a slave is no longer offered whip or slap (`Actions.WeaponsForbidden`, `TortureMethods.cpp` `ReadMask`, panel `!whip` / `!slap`); `Torture_Target` falls back to punch, `ArmTorture` refuses the tool, `TortureSlot.Validate` re-picks an unusable method on load.
- Fix: a `Torture_Target` victim walked away and no punch landed. The victim (NPC) of `Torture_Target` and of running tortures now holds still (override 0x828) and cowers (Skyrim.esm `IdleCoweringLoose` 0x0EFC68, `IdleCowering`, re-sent every 3 s, not while downed) until the torture ends (`Actions.HoldVictim` / `KeepCowering` / `ReleaseVictim`, list `injury_engine.held_victims` released on load). `Torture_Target` strikes through the DLL strike chain: `StartStrikes` gains `maxSwings` (the chain ends itself after the last swing); the Papyrus `StrikeOnce` / `WaitAttackStop` / `DrawAndWait` / `OnAnimationEvent` path is removed.
- Fix (09:59 retest): after each whip swing the torturer walked a semicircle back in. Inside 2 x reach the strike chain now glides the torturer straight in (`Actor::SetPosition` every frame, facing the victim) to ~1 m and swings again; `Injury_Engine_Close` / the slot's walk only beyond that. Whip reach is 95 units (each whip swing moves the torturer back), slap / punch 80.
- Fix: the fire / frost / shock beam went past the victim's side. The chain launches the spell's projectile from the right hand's magic node aimed at the victim's chest (`Projectile::Launch`; verbose `aimed` line), `CastSpellImmediate` only as a fallback.
- TargetMenu torture panel with no target (or on the player): `TortureStatus` answers with the running torture nearest the player, so the panel shows that pair with "stop".
- Optional begin / end narration for running tortures (`Actions.NarrateTorture`): new source text keys `action.begin`, `action.end`; new settings "Torture begins" / "Torture ends" (`injury_engine.narration.torture_begin_mode` / `torture_end_mode`, Direct Narration / Event / Silent). A method switch, death, combat or unload says nothing.
- TargetMenu torture panel: nothing is defaulted until `TortureStatus` answers; on someone torturing or tortured the running pair is kept, otherwise the menu's actor is the tortured; the player is never the default tortured. Verbose `TortureStatus` trace.
- Fix: a strike in progress when the torture was stopped still lashed, and the slot's trace then hit a None victim. `StrikeOnce` returns -1 once `injury_engine.in_action` is unset; `Tick` works on local copies of the victim and source.
- Fix: quest `Injury_Engine_Torture` aliases Torturer1..4 had no `ID` (Spriggit leaves out ID 0), so their slot scripts did not bind and only one torture could run.
- `Torture_Target` retired (YAML deleted; `Actions.TortureTarget` kept as a wrapper to `BeginTorture(..., few_strikes)`; `WalkTo` / `StillStriking` removed). `SpeakerTorturesTarget` / `TargetTorturesSpeaker` gain param `hits` (`few|many`): few = a short torture of `injury_engine.action.few_strikes` strikes (new setting, default 3, replaces `max_strikes`; spells: that many seconds of casting), ending with reason `done` (`TortureSlot` `max_swings` / `swings_done` / `chain_swings` / `cast_time`, `FewStrikesDone`, `EndChain`; `StartTorture` / `Begin` / `BeginTorture` take `maxSwings`); many = until stopped. The panel always starts many.
- `hits` is now `3|9|many` (`StrikesOfHits`: a count = that many strikes, max `MAX_HITS` 50; `few` still = `few_strikes`; `many`, `12+`, empty = until stopped). The SexLab torture panel gains a **hits** pulldown 3 / 9 / 12+ (12+ sent as `many`, default); `TM_StartTorture` takes `hits`, and the option JSON maps it.
- New GLOB `injury_engine_installed` (0x82B, constant 1). SkyrimNet_SexLab's `SexLab_Punish_Whipping_Oral_Target` / `_Speaker` (Whip) gate on `get_global_value injury_engine_installed != 1`, so they are not offered with Injury Engine loaded.
- A victim's collapse into torture bleedout ends the torture again (`StopReason` `collapsed`), with the new source text `action.end_collapsed` (all eight torture files) under "Torture ends"; `action.end` also covers `done`. `BeginTorture` refuses a downed victim. While the torture runs the NPC victim cowers.

### Narration
- Fix: the torture scene's first direct line named no body part and joined the level text with ", The ..." ("Bob hits Coralyn with burning hot flames, The heat builds ..."). It now reads like the event: "... hitting Coralyn's left leg. The heat builds ..." (`AttackLine`, scene start).

### Install / settings
- New dashboard setting `injury_engine.action.torture_max_seconds` ("Torture time limit (seconds)", Action, default 180, 0 = no limit).
- `injury_engine.action.require_whip` ("NPC must already carry a whip") now defaults to off (`whipping.json`, `manifest.yaml`, GLOB 0x801 = 0). A dashboard value saved earlier is kept.
- ESP: QUST `Injury_Engine_Torture` 0x826, PACK 0x827 / 0x828, FACT 0x829 / 0x82A. Release packs `PrismaUI/`.

### Wounds / healing
- Torture injury files: new text keys `action.command` / `action.stop_command`.

## [0.2.3](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.3) — since [0.2.2](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.2)

Verified in game.

### Install / settings
- New dashboard setting `injury_engine.death.soil_chance` ("Bowels empty at death (%)", category Narration, float 0..100, default 10): the chance that a humanoid's bowels empty (`death.soil` line) when a killing blow is narrated. 0 = never. Papyrus `ApplyPluginConfig` passes it to the new native `Injury_Engine_Engine.SetSoilChance` (trace `soil:`; debug log `soil chance N%`).

### Wounds / healing
- Injury JSON key `death.soil_chance` is renamed `death.soil_scale` and is now a weight relative to humanoid (1): chance = min(1, setting / 100 × weight); weight 0 = never. Third-party injury JSON must rename the key; an old `soil_chance` is ignored, so that source never gets the line.
- Shipped weights (old chance / 0.4, ratios kept): 1 every humanoid source except `draining`, beast_humanoid, bird, humanoid_werewolf, quadruped; 0.75 construct, dragon, dragon_undead, humanoid_vampire, insectoid; 0.5 crustacean, dragon_skeletal, fish, plant, tentacled; 0.25 elemental, spectral_dragon, spirit; 0 humanoid `draining`, humanoid_undead.
- The default humanoid chance drops from 40% to 10%. Debug log per death: `death soil chance X (humanoid N%, weight W)`.

### Docs
- README settings row, `docs/developers/papyrus.md`, `injuries/guide.md` (`soil`, `soil_scale`), CLAUDE.md (Killing blows), KNOWLEDGEBASE.md (essential NPCs never die, so they get no killing-blow narration).

## [0.2.2](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.2) — since [0.2.1](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.1)

Not yet verified in game (built and packaged only).

### Wounds / healing
- UBE and other custom vampire races got draugr (humanoid_undead) wound text: playable vampire races carry `ActorTypeUndead`. `races.json` now has a keyword rule `Vampire` + `ActorTypeNPC` -> humanoid before the undead rule, and a new key `race_strip_prefixes` (`["00UBE_"]`): a race whose EditorID starts with one of these texts also matches the `races` entry without it (`00UBE_NordRaceVampire` -> `NordRaceVampire`). Log rule `race (prefix 00ube_)`.

### Docs
- `injuries/guide.md` (Groups: `race_strip_prefixes`, keyword order), CLAUDE.md (Race groups), KNOWLEDGEBASE.md (vampire races and the undead keyword rule).

## [0.2.1](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.1) — since [0.2.0](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.0)

### Wounds / healing
- Arrows have their own injury type: new health source `arrow` (`injuries/humanoid/arrow.json`, "Arrow Wounds") claims bow and crossbow hits, so they are narrated as shots ("Dwimm shoots an arrow into the draugr hitting ...", `narration.session`) with arrow looks, feels and death lines instead of dagger stabs. `piercing` keeps daggers only.
- Every creature group has its own arrow text (`injuries/<group>/arrow.json`): draugr, vampire lord, werewolves, trolls, animals, birds, insects, mudcrabs, fish, netch, spriggans, Dwarven machines, atronachs, spirits and all four dragon groups. Humanoid sexual parts have `text.arrow`.
- Vampire and spell damage has its own injury types (`injuries/humanoid/`): `draining` ("Life Drain": Vampiric Drain, Skyrim.esm MGEF 0x0F5B57, and every Absorb Health effect: staves, enchantments, Vampire Lord drain), `poisoning` ("Poison": every ResistPoison Health effect: poison spells, weapon poisons, creature venom), `clawing` ("Claw Wounds": Vampire Lord unarmed attacks, classify key `attacker_races`, before `mauling`) and `blood_magic` ("Blood Magic": no vanilla spell; magic effects with keyword `Injury_Engine_BloodMagic` / `MagicBloodMagic`, a hook for spell mods). Every race group has its own text for all four (`injuries/<group>/<source>.json`), humanoid sexual parts too.
- Spells no rule names no longer read as the weapon in the caster's other hand or a punch: an unmatched Health damage effect is `generic`. Value-modifier ticks (plain, dual and now Absorb) are classified by their own effect (`Classifier::MagicScope`). New classify keys `absorb`, `effect_keywords`, `attacker_races`, `resist: ResistPoison`; `effect_file` / `effect_id` now work for health sources. Log line `health effect:` (info, throttled) shows each Health effect's archetype, resist and keywords.
- A bash with a bow or crossbow is `bludgeoning` (new classify key `bash`; the hit sink reads the `TESHitEvent` kBashAttack flag, the melee `ProcessHitData` hook the `HitData` kBash / kTimedBash flags; arrows on actors carry no projectile and pass through the melee hook, so neither counts as a bash).

### Docs
- New guide [docs/authors/custom-weapons.md](docs/authors/custom-weapons.md): giving a weapon or spell mod its own injury text (classify rules `weapon_file` / `weapon_id`, `effect_file` / `effect_id`, `effect_keywords`).

## [0.2.0](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.2.0) — since [0.1.6](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.6)

0.1.7 was never released; its overlay move to Magelight UI ships here.

### Wounds / healing
- Race groups: every race maps to an injury group (`SKSE/Plugins/Injury_Engine/races.json`: `actors`, `races`, `race_forms`, `race_contains`, `keywords`, `default_group`), and each group has its own body parts and wound text in `injuries/<group>/` (`body.json`, optional `common.json` with `health` / `torture` blocks and `skip`, optional per-source patches, optional `sexual_parts.json`). Schema: `injuries/guide.md` (Groups). The humanoid sources moved to `injuries/humanoid/`.
- Groups shipped: `humanoid`, `humanoid_undead` (draugr, skeletons, dragon priests), `humanoid_werewolf` (werewolves, werebears), `humanoid_vampire` (vampire lord), `insectoid` (spiders, chaurus, scribs, ash hoppers), `quadruped` (wolves, bears, horses, sabre cats, deer and other animals), `beast_humanoid` (trolls, lurkers), `plant` (spriggans), `dragon`, `dragon_undead` (Durnehviir), `dragon_skeletal`, `spectral_dragon`, `construct` (Dwarven machines), `elemental` (atronachs, gargoyles, ash guardians), `spirit` (wisps, ice wraiths, ghosts), `tentacled` (netch, seekers), `crustacean` (mudcrabs), `fish` (slaughterfish), `bird` (chickens, hawks, cliff racers).
- Bodies hold up to 16 parts (core, sexual, lungs); a group may set `bleedout` and `disabled_sources`. Groups without lungs let drowning pass through. An actor keeps the group of its first tracked wound until fully healed. Co-save version 8 stores the group and part count per actor; versions 2-7 still load.
- Sexual parts on insectoid, werewolf, undead and vampire lord bodies have their own text. A group's `sexual_parts.json` may now hold one `health` and one `torture` block that covers every source of that model (a `text.<source id>` entry still wins).
- `races.json`: Durnehviir (Dawnguard.esm `DLC1Durnehviir` 0x0030D8 and the summon 0x00C71A) is `dragon_undead` by actor, since he shares `DLC1UndeadDragonRace` with the skeletal dragons. Skyrim.esm 0x1052A3 is `UndeadDragonRace` and maps to `dragon_skeletal` (it was listed as the living dragon race).
- Werewolf and werebear feeding is its own healing source (`kSourceFeed` = 6): the line is `session.json` `heal_feed.<werewolf|werebear>` followed by the heal map (`heal_feed.wounds` when only real wounds), and nothing at all when the beast was at full health.
- Fortify Health / Courage is not read as healing (`EffectiveHealth`), and a max-health buff ending on a wounded actor no longer leaves a phantom `generic` wound (`EffectSink`, `TESActiveEffectApplyRemoveEvent`).
- The fully healed line uses the wording of the last torture type (`g_healEventSource`); the separate "pain gone" event is gone.

### Narration / prompts
- `External_Damage(narrate = False)` lands the wound silently (new native `RealHitQuiet`; a killing blow is still narrated). With `narrate`, the cause event has its own id `cause_<type>_<attacker>_to_<victim>`.

### Torture / action
- `Torture_Target`: one action per speaker at a time (`injury_engine.action_start`), and a padded whip lent for the action is marked and taken back on load (`Actions.ReturnLentWhips`).
- A whip or punch from an actor holding any other weapon in either hand is no longer treated as a non-hostile torture hit at the fight-reaction stage (`IsTortureAttacker`); the combat sink still calms it afterwards.
- Classification ignores a recent hit event from a different attacker, so two attackers on one victim are each classified by their own weapon.

### Papyrus
- New native `PartNameFor(actor, part)`: the Papyrus log (`Main.PartsText` / `PartsOf`) names the victim's own parts ("thorax", "muzzle", ...) for up to 16 parts instead of the 12 human names.
- The 0.2 s sync loop runs only for loaded tracked actors; unloaded actors heal by game time, and a `TESObjectLoadedEvent` sink restarts the loop when one loads again.
- Heal sessions keep their own event method (`KEY_HS_METH`) and find the session again after every yield (`HealFind`); late truce answers are no longer dropped.

### SKSE / overlay
- The overlay moved from PrismaUI to Magelight UI. `Overlay.cpp` uses the raw v4 API (vendored `SKSE_Source/lib/MagelightUI/MagelightUI_API.h`): `RegisterMod` (modId `Injury_Engine`, minimum host 1.7.1) and `CreateViewEx` (fullscreen, click-through, hidden, `Layer::Hud`). The page moved to `Magelight/Injury_Engine/views/overlay/index.html`. `injuryEngineUpdate(state, seq, reset)` and `OverlayJson` are unchanged; bars use each actor's own part count. See [docs/developers/overlay.md](docs/developers/overlay.md).
- The DOM-ready gate and its `AddTask` callback are gone: calls made before the page loads are queued by the host, and an `onEvent` callback logs DOM ready, load failures, render death and page errors to `Injury_Engine.log`.
- VR: the `Actor::HandleHealthDamage` hook is installed at vtable slot 0x106 (SE / AE keep 0x104). The `ProcessHitData` and `GetFactionFightReaction` call hooks stay off on VR. Not tested in game on VR.
- Engine health changes made under the plugin lock are batched and applied after the unlock (`HealthBatch`), and JSON with invalid UTF-8 in actor names no longer throws (`error_handler_t::replace`).
- `DumpRaces` logs every race with its group at game start (`race dump:` lines in `Injury_Engine.log`).

### Install / settings
- Requires Magelight UI 1.7.1 or later as a separate download (not bundled); PrismaUI is no longer required. Without a suitable Magelight UI the log warns, there is no overlay and the rest of the mod works.
- Removed the settings `injury_engine.narration.cooldown` and `injury_engine.narration.torture_narration_window_size` (no longer used). The Injury Ranges fields now start at 1. Narration mode descriptions describe the reply gate.
- `make release` stages `Magelight/` instead of `PrismaUI/`, and runs `make papyrus` (stops on a compile error).

### Docs
- `injuries/guide.md` Groups section (folder layout, `races.json` order, `sexual_parts.json` model blocks); `KNOWLEDGEBASE.md` race-group pitfalls.

## [0.1.6](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.6) — since [0.1.5](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.5)

### Combat
- Unarmed hits by an attacker in combat are always real `bludgeoning` (`Classifier::UnarmedMatches`). Before, the out-of-combat `punching` rule also matched in combat unless `injury_engine.body.punch_combat_health` was on (off by default), so vanilla mages out of magicka punching the player caused torture damage, and healing made health jump. The setting and the native `SetPunchCombatHealth` are removed. Torture spells and the padded whip stay torture in combat. A `Start_Fighting` brawl is now real damage.
- Diary of Mine's "Slap with hand" (`DOMSlap`, DiaryOfMine.esm 0x404724) is `slapping` torture in or out of combat. It is a OneHandSword, so before it read as real `slashing`. New classify rule keys `weapon_file` / `weapon_id` name one weapon form; `MatchWeapon` checks them before the weapon type. A torture weapon also counts in `IsTortureAttacker` (no combat from the hit) and in the hit sink's calm. A plugin that is not loaded leaves the rule inactive (info line).

### Healing
- Healing costs the health the torture took, as in the base game. Healing a part lowers its torture maximum by one and clamps every type to it (the same rule as real damage replacing torture), so mixed torture types on one part heal from the worst down instead of every type dropping by one. `ConvertHealth` tries the other point kind (torture / real) before giving up on a budget. Healing-source health left over below a whole point is kept per actor in `g_healCredit` (converted at full value later, cleared on load / new game) instead of being taken back as regen after the session ends.

## [0.1.5](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.5) — since [0.1.4](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.4)

### Integration
- New mod event `Injury_Engine_Torture` (`Form attacker, Form victim, String source, Int hits, String cause`). It is sent for every torture batch that lands: hooked hits, lashes, `Torture_Target`, and `External_*`, narrated or silent (including `External_TortureText`). Attacker is None when there is no attacker. SkyrimNet_DOM uses it to count torture as a DOM punishment.
- New mod event `Injury_Engine_HealStart` (`Form caster, Form target, Int source`). It is sent once when a healing source opens a heal session (`NarrateSourceHeal`, HEAL_START; source 1 spell / 2 staff / 3 potion / 4 other magic / 5 food). SkyrimNet_DOM uses it for Healing Hands comfort.

### Healing
- Food and ingredients that restore health are their own healing source (`kSourceFood` = 5): the heal start line is now `session.json` `heal_food` ("Amy eats the Apple Pie and feels better.", "drinks" for food with the potion drinking sound) instead of the magic "warm yellow light" text, and the session has no caster, so the line no longer reads as someone else (the player) healing the eater. Pain-gone / fully-healed lines use the `.none` wording; no stopped line.
- Ambient healing no longer narrates: a spell an unhurt NPC casts on itself (regen abilities from other mods re-applied every few seconds) opens no heal session, and any unhurt actor gets at most one heal start per 60 s. Healing a wounded actor, the player's own cast and food are unchanged. The `heal start` log line now names the item.
- Group heal lines are more careful: "no wounds to mend" is judged at heal start (an actor healed within the hold no longer reads as unhurt); only starts of the same caster and the same spell / staff / potion group (no caster: never); a closed reply gate holds the group line instead of dropping it, and a missing `heal_group` text falls back to one line per target.

## [0.1.4](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.4) — since [0.1.3](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.3)

### Wounds / healing
- Real points use their own scale: 1 point = 1% of max health (`Body::realMax` core 100; sexual parts 10 / 5 via `sexual_parts.json` `real_max`). Co-save version 7; version 6 and older real points are converted on load. Torture points are unchanged.
- Real stages come from the new Injury Ranges settings `injury_engine.ranges.minor_min` / `major_min` / `severe_min` (25 / 75 / 90, `SetInjuryRanges`, `RealStage`). A hit whose parts all stay below minor pushes no `HitEntry`, so it is not narrated.
- Missing-health caps: `RealCaps` / `FitRealToHealth` cap each part at the body's missing health share of its real max and clamp the real total to the missing health beyond the torture hold.
- `OnDamage` ignores health-model hits that land at or below 0 health (before `IsDead`), so the death record names the real killing blow.

### Install / settings
- Torture gear renamed to "Torture <name>" so it sorts together: WEAP 0x803 Torture Padded Whip, SPEL 0x816–0x818 and MGEF 0x813–0x815 Torture Flames / Frostbite / Sparks (FULL names only; FormIDs and EditorIDs unchanged).
- Dashboard: the four narration mode selects stay in "Narration", Injury Ranges follows, and the other `injury_engine.narration.*` fields move to a new "Narration Options" section (keys and defaults unchanged). README settings table reordered to match.

### Narration
- Death lines wait for the reply gate: a closed gate holds the line (`Main.DeathHold`, StorageUtil lists `KEY_DP_*` on the Main quest) and `DeathTick` (from `OnUpdate`, which keeps looping while one is held) retries it for `DEATH_WAIT` (1 s), then sends the `injury_death` event. Before, a killing blow 1–2 s after a hit narration always became an event in combat.
- `ClaimNarration` also opens when the last DirectNarration's target (`last_direct_target`, set by `NoteDirect`) is dead, since its reply never comes.
- Verbose logging: `NarrateInjury` / `NarrateDeaths` log why a hit or death got no DirectNarration (mode / cooloff / not visible / gate); the closed-gate `ClaimNarration` line is logged at most once a second.

### Docs
- `CLAUDE.md`, `README.md`, `injuries/guide.md`, `docs/developers/papyrus.md` and `docs/authors/actions.md` describe the real scale, Injury Ranges and the renamed gear; KNOWLEDGEBASE adds the 0-health killing-blow hit, the SkyrimNet prompt editor override that shadows plugin prompts, and the reply gate that starved death lines in combat.

## [0.1.3](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.3) — since [0.1.2](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.2)

### Narration / prompts
- `InjuryEngine::StateJson` adds `healed` (`session.json` `healed`, default "{name} is completely healed.", rendered with `NarrationVars`) when `sources` is empty and the actor is alive; `character_bio/0420_injury_looks.prompt` prints it, so followers drop wounds that are only left in the dialogue history.

### Wounds / healing
- Buff endings that skip the 0x20 / `kTemporary` marks (a mod Courage re-applied by Ocato's Recital: only an attacker-less `HandleHealthDamage(-30)`) no longer land as generic wounds: `Hooks.cpp` `HandleHealthDamage` passes an attacker-less loss larger than the Health `kDamage` modifier through as a buff change (`[buff] ... shrink:true`, `HealthDamaged`), and `InjuryEngine::ResolveUncaused` caps `top` at the current max health. `[hook] HandleHealthDamage` debug line adds `damageMod`.
- Real hits smaller than one point on an unwounded actor now add up: `InjuryEngine::OnDamage` keeps the carry of the erased State in `g_realCarry` (not saved) and seeds the next hit with it, clamped to the health the Health damage modifier still holds (not max minus current health, which a temporary Health buff can push below zero). Before, every such hit started from zero, so small weapons and damage over time never wounded a healthy actor.

## [0.1.2](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.2) — since [0.1.1](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.1)

Code-review fix pass ([checkpoints/reviews/checkpoint-v03.md](checkpoints/reviews/checkpoint-v03.md)).

### Torture / action
- Truce partners: per-NPC StorageUtil lists `injury_engine.truce_partners` / `injury_engine.truce_partner_until`, each partner with its own end; `RestoreExpiredTruces` prunes and re-notes each on load; `Start_Fighting` removes both fighters from every list. A pre-0.1.2 `injury_engine.truce_with` is migrated.
- Truce requests carry a ticket (`TruceDecision.cpp`): a late LLM or message-box answer for a timed-out, replaced or earlier-load request is ignored. The decision timeline reads `data` (falling back to `text`), every field `is_string()`-safe.
- Queued combat stops re-check the calm / truce on the game thread, so `Start_Fighting` (`ForgetCalm` / `ForgetTruces`) in between wins.
- `injury_engine.in_action_time` is refreshed on each strike; `Injury_Engine_LashEffect` clears an `in_action` flag older than 3 s or stamped in the future, so a load mid-`Torture_Target` no longer swallows real lashes.

### Wounds / healing
- Falls must be physically plausible: `Classifier::ClassifyFall` also needs `fallTime >= 0.3 s` and a drop no larger than `686 × max(gravity, 1) × t² + 100` units. `fallStartHeight` is stale between falls, so a brief `fallTime` on a step read a buff ending as a fall ("Camilla Valerius stumbles"). An accepted landing logs an info `landing` line.
- Buff changes are not wounds: a Recover-flagged Health effect going negative (`ValueModifierEffect::ModifyActorValue`, e.g. Fortify Health from Courage ending) or a negative `kTemporary` Health `ModActorValue` marks the actor (`Classifier::NoteBuffChange`). For 1 s after the mark, and inside that effect's call, attacker-less Health damage passes through unclassified (always-on, throttled `[buff]` info line), and held uncaused damage near a mark is dropped (`dropped (buff change)`).

### Papyrus
- `sync_draining` / `deaths_draining` drain flags (as `hits_draining`); `OnUpdate` skips its `SyncHealth` while another thread drains.
- Scene / heal indices are found again by their actors (`SceneIndexOf`, `HealFind`) after yielding calls.
- `Setup` drops every torture pair and heal session (`ClearSessions`) and clears `heal_tick_active`; a future stamp counts as expired.
- New scene state `SC_WAITING_HIDDEN`: a pending torture start out of sight waits instead of being cancelled.
- A heal session with a held start line (`KEY_HS_PEND`) lives `torture_maximum_break + reply_timeout`.
- `Strike` (External API) routes landed hits through the scene and reply gate.

### SKSE / overlay
- `ProcessHitData` classifies the swing (`HitData.weapon`) with `Classifier::ClassifyMelee`, not the equipped gear or a live spell effect; its "already handled" mark is per victim (`MarkHandled` / `TakeHandled`).
- A stored Padded Whip hit event no longer answers every damage call in its window; `Classify` falls through to the hands, the live torture effect and drowning.
- `Classifier::ResetSession` on kPreLoadGame / kNewGame clears truces, hit / effect / calm caches and releases `kIgnoreFriendlyHits`; a background timer releases friend-hit flags when the sync loop is not running.
- Classify effect and ignore-weapon forms are resolved to FormIDs once in `Classifier::Init` (no per-tick `LookupForm`).
- Hit, sync and death result buffers hold FormIDs, resolved in the read native; an empty take no longer clears them.
- A hit that clears the last torture point now stands the actor up (`Erase`); RNG draws are locked; `Revert` clears `g_hitUnarmed` / `g_hitCounts`.
- With sexual parts on, the lungs are no longer a torture part or in the health capacity.
- Overlay: `injuryEngineUpdate(state, seq, reset)`; the page drops older pushes, one pending payload and one queued task (`Overlay.cpp`, `overlay.html`).
- One `AllocTrampoline(28)`; `UnderwaterProbe` exits early on cheap flags.

### Install / settings
- Injury JSON hardening (`InjuryConfig.cpp`): a wrong field type skips that classify rule or that source's hook block, not the whole load; non-bool `npc` / `combat` skips the rule; `overlay.order` is range-checked; bad region indices (missing `sexual_parts.json`) are remapped to `body` with a warning.

## [0.1.1](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.1) — since [0.1.0](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.0)

### Wounds / healing
- Drowning: `injuries/drowning.json` wounds the internal part `lungs` (index 11, body weight 0, no cap, stage by the share of max health the water took; `lungs` block `medium` / `severe`). Detected by `Classifier::ClassifyDrown` (no hit form or attacker, `kUnderwater` or submerged level, no WaterBreathing). Co-save version 6; version 5 saves load with empty lungs.
- `injury_engine.body.uncaused_min_percent` (default 5): health lost with no attacker, hit event or real fall (other mods' scripts) becomes a wound only if it is still missing about 1.5 s later and is at least this share of max health.
- Real damage no longer lands on switched-off body parts (`PickPart` takes only active parts).

### SKSE / overlay
- Fixed a game freeze (no crash log): `InjuryEngine::OnDamage` could loop forever on an actor-update worker while holding the plugin lock when every tortured part was full and the rest of a hit was less than one torture point. `PickPart(..., canReplace)` now skips those parts, and the loop stops after 1000 rounds with an error line in `Injury_Engine.log`.
- A real health spell effect on the victim (`Classifier::NoteEffect`, `g_realMagic`) now wins over the unarmed rule, so a Fireball tick from an empty-handed caster is burning, not `punching`.

### Install / settings
- The FOMOD has two optional, pre-checked (Recommended) options:
  - "Add fight/stop/yield actions" installs `Start_Fighting`, `Stop_Fighting` and `Stop_Fighting_by_Yielding` with the `accept_truce` / `accept_surrender` decision prompts (folder `fight_actions`). `Torture_Target` is always installed.
  - "Show torture overlay" keeps `injury_engine.overlay.enabled` on by default (folder `overlay`); unchecked, the core copies of `manifest.yaml` and `whipping.json` default it to off (`python_scripts/fomod-overlay-off.py`). A value already saved in the dashboard is kept.
- Installer image `images/injury-engine.jpg` on the module and both options.

## [0.1.0](https://github.com/GoodProvider/Injury_Engine/releases/tag/0.1.0) — initial release

### Torture / action
- Torture types `whipping`, `pinching`, `slapping`, `pulling`, `punching`, `fire`, `frost`, `shock` (`injuries/*.json`, `model: "torture"`). One value per (type, part); a part counts only its worst type; healing a part lowers every type on it.
- Padded whip `Injury_Engine_PaddedWhip` (WEAP 0x803, COBJ recipe, `NonHostile`); a real hit runs `Injury_Engine_LashEnch` → `Injury_Engine_LashEffect` → `Main.OnLash`. Weapon, impact data, sounds and welt decal come from PAH Diary Of Mine (DOM not required).
- Spells Flames / Frostbite / Sparks (torture) (SPEL 0x816–0x818, MGEF 0x813–0x815, non-hostile copies 0x822–0x825) cause `fire` / `frost` / `shock`; vanilla spells stay real damage. Unarmed hits by an attacker out of combat are `punching` (in combat too unless `injury_engine.body.punch_combat_health`).
- Torture can't kill: `ValueModifierEffect::ModifyActorValue` and `ProcessHitData` hooks turn torture health ticks and punches into torture points, and health is never taken below 10% by torture. Torture bleedout (`injury_engine.body.torture_bleedout`): a victim at 15% health collapses until healed.
- Torture is not aggression: lashes and out-of-combat punches start no combat (`GetFactionFightReaction` hook, `kIgnoreFriendlyHits`), and a combat start within 3 s of a torture hit is stopped. Vanilla hit barks are silenced on torture victims (`Injury_Engine_QuietMarker`, `Injury_Engine_QuietDialogue`).
- LLM actions ship as SkyrimNet YAML (`external/goodprovider.injuryengine/actions/`). See [docs/authors/actions.md](docs/authors/actions.md).
  - `Torture_Target` (target, type `whip|pinch|slap|pull|punch`, strikes capped by `injury_engine.action.max_strikes`); whipping needs the padded whip (`injury_engine.action.require_whip`).
  - `Stop_Fighting` / `Stop_Fighting_by_Yielding`: the target decides through SkyrimNet's decision model (templates `prompts/decisions/injury_engine/accept_truce` / `accept_surrender`, API v12+); with the player as target a vanilla Yes / No box asks. Accepted: both stand down and Aggression is 0 for 24 game hours, guarded against new combat between the pair (`Classifier::NoteTruce`).
  - `Start_Fighting`: restores Aggression, drops the torture calm and truce guard, then starts combat.

### Wounds / healing
- Real damage by type: `slashing`, `piercing`, `bludgeoning`, `burning`, `freezing`, `shocking`, `mauling`, `falling`, `generic` (`model: "health"`; `HandleHealthDamage` / `ModActorValue` hooks, `Classifier`). Health capacity is the sum of the actor's parts.
- `model: "both"` files hold a torture and a health source (`falling.json`; the health half is `falling_real`). Other mods can ship their own `injuries/<id>.json` (SkyrimNet_Leashed: leash dragging). Schema: `injuries/guide.md`.
- Six body parts (face, back, arms, legs) plus optional sexual parts (`injury_engine.body.include_sexual_parts`, `injuries/sexual_parts.json`).
- Real damage replaces torture damage on its part first, so a tortured actor dies only after its torture wounds are replaced.
- Healing over game time (`injury_engine.healing.hours_per_point`), by natural regeneration (`injury_engine.healing.regen_rate`) and by healing spells, staffs and potions, which open a heal session; `injury_engine.healing.give_healing_hands`.
- `Injury_Engine.dll` (`InjuryEngine`) tracks every actor per part and source in the SKSE co-save (version 5).

### Narration / prompts
- All narration text is rendered in C++ from the injury JSON (`HitText`, `SceneText`, `HealMapText`, `DeathText`); no numbers reach the LLM ([docs/authors/prompts.md](docs/authors/prompts.md#no-numbers)).
- Torture scene: one combined line for all (attacker, victim) pairs in sight: `start`, `again` every `injury_engine.narration.torture_direct_narration_gap`, `switch` on a change of method; dropped after `injury_engine.narration.torture_maximum_break`.
- Heal sessions narrate start and progress by heal level; real hits and killing blows are narrated per `injury_engine.narration.injury_mode` / `healing_mode` / `death_mode` / `torture_mode` (Direct Narration, Event, Silent).
- Reply gate: each automatic narration waits for SkyrimNet's spoken reply to the last one, or `injury_engine.narration.reply_timeout`.
- Prompts `character_bio/0420_injury_looks.prompt` and `user_final_instructions/0420_injury_feels.prompt` over decorator `injury_engine_injuries(uuid)`. See [docs/reference/json-keys.md](docs/reference/json-keys.md).

### Papyrus
- External API on `Injury_Engine_Main`: `External_Damage` (preferred), `External_Injure`, `External_Torture`, `External_TortureText`, `External_Strike`, `External_Heal`, `External_PartPoints`, `External_SexualParts`, `External_SetSexualParts`. See [docs/developers/papyrus.md](docs/developers/papyrus.md).

### SKSE / overlay
- PrismaUI overlay `PrismaUI/views/Injury_Engine/overlay.html` (`injury_engine.overlay.enabled`): a "Torture Damage" bar per tortured actor in the last torture type's color, light blue while healing, red where real damage replaced torture; fades 3 s after the last change. See [docs/developers/overlay.md](docs/developers/overlay.md).
- Built against MinLL/CommonLibVR 4.39.5 (MIT) through the overlay port `SKSE_Source/vcpkg-ports/commonlibsse-ng-fork`.

### Install / settings
- FOMOD (core only) built by `make release`; `python_scripts/check-version.py` checks the version in the Makefile, both manifests, `CMakeLists.txt` and `version.rc`.
- Requires SkyrimNet Beta 25 (0.25.0) or later, SKSE, Address Library, PapyrusUtil SE and PrismaUI.
- Dashboard settings `injury_engine.*` (`config/plugins/Injury_Engine/manifest.yaml`); full list in the README. `injury_engine.debug.verbose_logging` for troubleshooting.

### Docs
- README, AGENTS.md, KNOWLEDGEBASE.md, `docs/`, [release-guide.md](release-guide.md); MIT `LICENSE`.
