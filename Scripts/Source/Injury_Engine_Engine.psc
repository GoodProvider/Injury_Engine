Scriptname Injury_Engine_Engine Hidden

; Natives from Injury_Engine.dll (SKSE_Source/src/Papyrus_Engine.cpp).
; InjuryEngine: per-actor injury per source (whipping, slashing, ...) per body part. Part indices here are the
; humanoid body's (0 face, 1 left arm, 2 right arm, 3 back, 4 left leg, 5 right leg, with "include sexual parts"
; 6 nipples, 7 pussy, 8 penis, 9 lips, 10 ass hole; 11 lungs, drowning only); other race groups (races.json) have
; their own bodies and map these by name or region. All data and text come from
; SKSE/Plugins/Injury_Engine/injuries/<group>/<source>.json (see injuries/guide.md); sources are named by id.
; Torture wounds hold health down (90% of max health at full damage, never below 10%); real damage replaces them
; first; healing above the wounded level converts back into points in SyncHealth.

; Hit code: fresh * 100000000 + source * 1000000 + part mask * 10 + level
;   fresh: the victim had no open wounds before (1/0); source: index (SourceId); part mask: bit per part;
;   level: worst part state before the hit (0 undamaged, 1 light, 2 medium, 3 severe).

; Torture hit (source id of a model "torture" file: "whipping", "slapping", ...) on a random part (the type's
; part_weights); takes the health the part's new maximum holds down
; (never below 10% of max health). Returns a hit code, or -1 for None/dead actors and unknown sources.
Int Function Hit(Actor akActor, Actor attacker, String sourceId) global native

; Hit on one part (PartIndex). -1, a part outside the active set (sexual parts off) or one the actor's sex lacks: random.
Int Function HitPart(Actor akActor, Actor attacker, String sourceId, Int part) global native

; Scripted real damage: points damage points of the health source with file id sourceId (a model "health" file, or
; the health half of a "both" file such as "falling"), applied like a hooked hit: torture wounds absorb their share,
; the rest is taken from health (can kill), and the hit is queued for NarrateRealHits. The part is picked as for an
; attack. Returns the source index, or -1 for None/dead actors and unknown sources.
Int Function RealHit(Actor akActor, Actor attacker, String sourceId, Int points) global native

; RealHit without narration: the wound lands the same way, but no hit is queued for NarrateRealHits (a killing blow
; is still narrated). External_Damage uses it for narrate False.
Int Function RealHitQuiet(Actor akActor, Actor attacker, String sourceId, Int points) global native

; True when sourceId (a file id) has a health model: a "health" file or a "both" file.
Bool Function HasHealth(String sourceId) global native

; A caller's heal (spell, potion): health becomes whip points healed on part first (-1: random), then any part;
; health rises by the points healed. Returns points healed (0 nothing open, -1 bad args).
Int Function HealPart(Actor akActor, Int part, Float health) global native

; Part index by part name ("left arm", "ass hole") or region ("head" -> face); -1 when unknown or "".
Int Function PartIndex(String name) global native

; True if any damage is left (any source).
Bool Function HasOpenWounds(Actor akActor) global native

; True while a healing source (spell, staff, potion) works on the actor: its heal session is open.
; Opens with the HEAL_START sync event; a torture or real hit, heal stopped or fully healed closes it.
Bool Function IsHealing(Actor akActor) global native

; Real (non-whip) hits not yet narrated, as hit codes. HitVictims / HitAttackers are parallel to the last result
; (attacker may be None). The DLL sends mod event "Injury_Engine_Injury" when one is queued.
Int[] Function TakeHits() global native
Actor[] Function HitVictims() global native
Actor[] Function HitAttackers() global native

; Pending sync events (heal start / pain gone / ...) not yet taken; does not run health conversion.
; kind * 10000 + source * 1000 + percent. SyncActors / SyncCasters are parallel to the last result.
Int[] Function TakeSyncEvents() global native

; Converts healing on loaded tracked actors into points (all of it while a healing source is active or the
; actor has no whip wounds, otherwise natural regen at the regen rate). Returns the queued events as
; kind * 10000 + source * 1000 + percent:
;   kind: 0 heal start, 1 pain gone (damage reached 0), 2 fully healed (actor forgotten), 3 heal stopped
;   source: 0 none (regen / game time), 1 spell, 2 staff, 3 potion, 4 other magic, 5 food / ingredient,
;           6 werewolf / werebear feeding
; SyncActors / SyncCasters are parallel to the last result (caster may be None).
Int[] Function SyncHealth() global native
Actor[] Function SyncActors() global native
Actor[] Function SyncCasters() global native

; Tracked actors plus events and hits not yet taken.
Int Function TrackedCount() global native

; Narration noun for a part ("face", "left arm", ...); "" when the .dll is missing.
String Function PartName(Int part) global native
; Part name in the actor's own body (its race group: "thorax", "muzzle", ...); "" out of range or when the .dll is missing.
String Function PartNameFor(Actor akActor, Int part) global native

; Source id by index ("" out of range) and the number of sources loaded (0 = none found). A "both" file loads as
; two sources: the torture half under its id, the health half as "<id>_real".
String Function SourceId(Int source) global native
Int Function SourceCount() global native
; True for a torture type (whipping, pinching, slapping, pulling, punching, fire, frost, shock, falling, and any
; torture file another mod adds).
Bool Function IsTorture(String sourceId) global native
; Torture source id for an action alias ("whip", "pinch", ...) or for the source id itself. "" when none.
String Function SourceOfAlias(String alias) global native
; Action type list from each torture file's action.alias, joined with "|", action.order first.
String Function ActionAliases() global native

; Decorator data with text resolved for this actor (empty sources when no injury):
; {"sources":[{"id","looks_heading","feels_intro","feels_outro","parts":[{"part","region","stage","look","feel"}]}]}
String Function GetStateJson(Actor akActor) global native

; Torture points per part (time applied), parts the actor's sex has; total over all parts, out of max:
; {"total","max","parts":[{"name","points","max"}]}
String Function PartPointsJson(Actor akActor) global native

; SkyrimNetApi.PatchConfig JSON for one bool setting: "a.b.c", True -> {"a":{"b":{"c":true}}}.
; Never build JSON in Papyrus literals: this compiler keeps \" verbatim and "true" can come back as "TRUE".
String Function ConfigPatchBool(String path, Bool value) global native

; Narration text rendered from the JSON files. noCause leaves out narration.hit.by_* (the caller's cause leads instead).
; Killing blows (a death within a few seconds of a real hit): the rendered death lines. DeathVictims / DeathAttackers /
; DeathSources are parallel to the last result.
String[] Function TakeDeaths() global native
Actor[] Function DeathVictims() global native
Actor[] Function DeathAttackers() global native
String[] Function DeathSources() global native
; Death line of a health source (death block of its injuries JSON); part -1 = random main part. "" when the file has none.
String Function DeathText(String sourceId, Actor attacker, Actor victim, Int part = -1) global native
; Stop_Fighting: asks SkyrimNet's decision model whether target accepts speaker's offer to stop fighting
; (yield = True: Stop_Fighting_by_Yielding, whether target accepts speaker's surrender). The answer (refused when no
; decision can be asked) comes later: mod event "Injury_Engine_Truce", then TakeTruces.
Function AskTruce(Actor speaker, Actor target, Bool yield) global native
; Truce answers since the last call (count). TruceSpeakers / TruceTargets / TruceAccepted (1 accepted, 0 refused) /
; TruceYields (1 surrender, 0 truce offer) are parallel to it.
Int Function TakeTruces() global native
Actor[] Function TruceSpeakers() global native
Actor[] Function TruceTargets() global native
Int[] Function TruceAccepted() global native
Int[] Function TruceYields() global native
; Start_Fighting: drops the torture calm and the truce guard between a and b (they would stop a fight right after).
Function ForgetCalm(Actor a, Actor b) global native
; The torture calm's stop (StopCombat + StopCombatAndAlarmOnActor, no longer angry with the player), as an SKSE task.
Function StopFighting(Actor akActor) global native
; Accepted truce / surrender: until game time untilGameTime (days) a combat start between a and b (either way) is
; stopped at once, and a downed one of them that stands up stands down again. Not saved: Actions notes it again on load.
Function NoteTruce(Actor a, Actor b, Float untilGameTime) global native
; Start_Fighting: drops every truce guard akActor holds, with anyone.
Function ForgetTruces(Actor akActor) global native
String Function HitText(String sourceId, Actor attacker, Actor victim, Int mask, Int level, Int count, Bool noCause = false, Bool unarmedForm = false) global native
; Parallel to the last TakeHits() result (same index).
Bool Function HitUnarmed(Int index) global native
; Parallel to the last TakeHits() result: hits merged into that entry (1 when alone).
Int Function HitCount(Int index) global native
; Queues a hit code from Hit() for narration (merged and released at most once per second per victim, attacker and source).
Function QueueHit(Actor victim, Actor attacker, Int code) global native
; Writes a torture / heal / health line to Injury_Engine.log ("[hh:mm:ss] <category>:<narrationType>:<sessionType> <text>",
; narrationType = direct / event / short, sessionType = start / switch / update / finish).
Function LogLine(String category, String narrationType, String sessionType, String text) global native
; Heal session line: every part with torture points at its heal level (high / mid / low, the inverse of light /
; medium / severe) from its largest type, as narration.heal.level.<level> sentences. "" when nothing is left.
String Function HealMapText(Actor victim) global native
; kind / source as in SyncHealth; percent is turned into words (no numbers in narration).
; The feeling sentence of a hit level 0-3 (narration.hit.levels), rendered for the victim.
String Function LevelText(String sourceId, Actor victim, Int level) global native
String Function SourceHealText(Int kind, Int source, Int percent, Actor caster, Actor target) global native
; One line for several targets of the same cast (session.json heal_group), empty for food and feeding. Targets: Actor or Form array.
String Function SourceHealGroupText(Int source, Actor caster, Form[] targets) global native
; The spell / staff / potion of the actor's last heal start (None if unknown); heal starts group only on the same item.
Form Function HealItem(Actor akActor) global native
; Renders the string at a dotted path ("narration.summary.text", "action.no_whip") with {speaker}, {target} and
; {times} (words for count, from narration.summary.times).
; Combined torture narration for parallel lists of pairs (an attacker that is not an Actor means none); phase start, again, or switch.
String Function SceneText(String phase, Form[] attackers, Form[] victims, String[] sources, Int[] masks, Int[] levels) global native
String Function ActionText(String sourceId, String path, Actor speaker, Actor target, Int count) global native

; Raw value at a dotted path of injuries/<source>.json, placeholders untouched ("" / 0 when absent).
String Function Text(String sourceId, String path) global native
Int Function TextCount(String sourceId, String path) global native
Float Function Number(String sourceId, String path, Float fallback) global native

; Game hours for one point of damage to drain (or one point of healing to accumulate).
Function SetHoursPerPoint(Float hours) global native

; Percent of natural regeneration that heals whip wounds; the rest of that regen is taken back.
Function SetRegenRate(Float percent) global native

; Health damage with no attacker, hit event or real fall (other mods' scripts) becomes a wound only when the part that
; did not come back within about 1.5 s reaches this percent of max health. 0: any that sticks counts.
Function SetUncausedMinPercent(Float percent) global native

; Setting injury_engine.death.soil_chance (0..100): a humanoid's chance of the bowels empty line in the killing-blow
; narration; other creatures multiply it by their JSON death.soil_scale (humanoid 1, 0 never).
Function SetSoilChance(Float percent) global native

; Injury Ranges settings: the percent of a body part's real maximum where a real wound becomes minor / major / severe.
; Below minor a wound has no stage and is not narrated. The DLL clamps to 1..100 and keeps minor < major < severe.
Function SetInjuryRanges(Int minor, Int major, Int severe) global native

; "Show torture overlay": Magelight UI bars for tortured actors.
Function SetOverlayEnabled(Bool enabled) global native

; "Include sexual body parts": new hits, prompts and the overlay use parts 6..10 too.
Function SetIncludeSexualParts(Bool enabled) global native

; "Tortured victims collapse into bleedout until healed": torture at or below 15% health (body.bleedout_below)
; holds the victim in the bleedout idle until health is above it again.
Function SetTortureBleedout(Bool enabled) global native

; True while the actor is down: torture bleedout (the DLL only plays the bleedout idle, so Actor.IsBleedingOut, which
; reads the life state, stays False) or the game's own bleedout (life state and graph bool IsBleedingOut both bleedout;
; either alone is stale, Diary of Mine stands captured slaves up by idle and the life state stays). Use this, not IsBleedingOut.
Bool Function IsDowned(Actor akActor) global native

; How far torture has taken the actor toward the collapse: 0.0 = full health or no torture, 1.0 = at the torture
; bleedout line (body.bleedout_below of max health). The torture victim's pose switches at 0.5 (Actions.Cower).
Float Function TortureProgress(Actor akActor) global native

; "Verbose logging": debug lines in Injury_Engine.log.
Function SetVerboseLogging(Bool enabled) global native

Function Forget(Actor akActor) global native

; Running tortures (Injury_Engine_TortureSlot): the strikes run in the DLL. StartStrikes starts (or, already running,
; refreshes after a 3D reload) attacker's chain on victim: whip / slap / punch swing again on every attackStop (a
; watchdog re-swings after 2 s, drawing first when sheathed), whip = True queues a lash on each HitFrame (mod event
; Injury_Engine_Lash, TakeLashes); spell set = the Torture spell is cast from the right hand with Magicka drained at
; its cost per second, stopping when Magicka runs out and starting again at half of max Magicka; without a real tick
; from the cast the torture is applied directly. reach (units): above it no swing; the chain sends mod event
; Injury_Engine_Close (sender = attacker) once and swings again when back in reach. maxSwings > 0 (melee, a short torture):
; no swing after that many, and the chain ends itself (IsStriking False) once the last swing is over. Not saved.
Function StartStrikes(Actor attacker, Actor victim, Bool whip, Spell cast, Float reach, Int maxSwings = 0) global native
Function StopStrikes(Actor attacker) global native
Bool Function IsStriking(Actor attacker) global native
; True while the actor's attack (swing, bash) is not over (attack state not None). TortureSlot.Finish waits for it before
; giving the torturer's own weapons back: an open swing would land with them, a real hostile hit that starts combat.
Bool Function IsSwinging(Actor akActor) global native
Int Function SwingCount(Actor attacker) global native
; Whether attacker's strikes reached the victim since ResetLanded (a whip HitFrame, a real melee hit, a missed punch / slap
; landed directly, a spell tick); kept when the chain stops. The torture slot gives up when nothing lands in time.
Function ResetLanded(Actor attacker) global native
Bool Function HasLanded(Actor attacker) global native
; Queued whip lashes as [attacker, victim, attacker, victim, ...]; empties the queue.
Actor[] Function TakeLashes() global native
