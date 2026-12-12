Scriptname Injury_Engine_Main extends Quest

; Injuries:
;   The visible welt is an engine impact decal (WEAP -> IPDS -> IPCT -> TXST), copied from
;   PAH Diary Of Mine's padded whip. The engine owns decals (they vanish on cell change or
;   reload), so the wounds the LLM is told about are tracked separately by the C++ InjuryEngine
;   (Injury_Engine_Engine natives): per body part and per source (whipping, slashing, ...).
;   All injury data and text live in SKSE/Plugins/Injury_Engine/injuries/<source>.json.

Weapon Property PaddedWhip Auto
ImpactDataSet Property ImpactSet Auto
GlobalVariable Property require_whip_global Auto
Spell Property HealingHands Auto
; Torture Flames / Frostbite / Sparks: fire / frost / shock torture wounds instead of real damage
Spell Property TortureFlames Auto
Spell Property TortureFrostbite Auto
Spell Property TortureSparks Auto

String Property PLUGIN_CONFIG = "Plugin_Injury_Engine" AutoReadOnly
String Property SOURCE_WHIP = "whipping" AutoReadOnly
String Property KEY_IN_ACTION = "injury_engine.in_action" AutoReadOnly
; Real time the in-action flag was last refreshed (each torture slot tick). Older than IN_ACTION_STALE, or in the
; future (a new game process), the flag is left over from an action a load cut short.
String Property KEY_IN_ACTION_TIME = "injury_engine.in_action_time" AutoReadOnly
Float Property IN_ACTION_STALE = 3.0 AutoReadOnly
; Torture scene: parallel lists on this quest, one entry per (attacker, victim) pair (no attacker: this quest itself)
String Property KEY_SC_ATT = "injury_engine.sc_att" AutoReadOnly
String Property KEY_SC_VIC = "injury_engine.sc_vic" AutoReadOnly
String Property KEY_SC_SRC = "injury_engine.sc_src" AutoReadOnly
String Property KEY_SC_MASK = "injury_engine.sc_mask" AutoReadOnly
String Property KEY_SC_LEVEL = "injury_engine.sc_level" AutoReadOnly
String Property KEY_SC_COUNT = "injury_engine.sc_count" AutoReadOnly
String Property KEY_SC_LAST = "injury_engine.sc_last" AutoReadOnly
String Property KEY_SC_NARR = "injury_engine.sc_narr" AutoReadOnly
String Property KEY_SC_STATE = "injury_engine.sc_state" AutoReadOnly
String Property KEY_SC_SWITCH = "injury_engine.sc_switch" AutoReadOnly
String Property KEY_SC_CAUSE = "injury_engine.sc_cause" AutoReadOnly
; real time of the pair's first hit / 1 while its start line waits for a narration reason (ReasonHeld)
String Property KEY_SC_BORN = "injury_engine.sc_born" AutoReadOnly
String Property KEY_SC_HOLD = "injury_engine.sc_hold" AutoReadOnly
; Narration reason: StorageUtil keys on the victim, set by another mod (SkyrimNet_DOM: the punishment reason), read only
; here. The sentence ends torture start / switch lines of pairs whose attacker is KEY_REASON_BY (None: any attacker)
; while KEY_REASON_TIME is at most REASON_FRESH old ("" = decided, no reason). KEY_REASON_WAIT (deadline) holds start
; lines while a reason is on its way (at most REASON_WAIT_MAX ahead, 1 s slack; the provider writes it before the
; provisional reason, which would otherwise count as decided); KEY_REASON_EXPECTED ("until") holds a new pair's start
; up to REASON_GRACE for a fresh decision, since the provider hears of the hit only through an async mod event.
; All stamps are Utility.GetCurrentRealTime(); one in the future is from an earlier game process and ignored.
String Property KEY_REASON = "injury_engine.narration_reason" AutoReadOnly
String Property KEY_REASON_BY = "injury_engine.narration_reason_by" AutoReadOnly
String Property KEY_REASON_TIME = "injury_engine.narration_reason_time" AutoReadOnly
String Property KEY_REASON_WAIT = "injury_engine.narration_reason_wait" AutoReadOnly
String Property KEY_REASON_EXPECTED = "injury_engine.narration_reason_expected" AutoReadOnly
Float Property REASON_FRESH = 20.0 AutoReadOnly
Float Property REASON_GRACE = 1.5 AutoReadOnly
Float Property REASON_WAIT_MAX = 30.0 AutoReadOnly
; KEY_SC_STATE values: not narrated yet / narrated and in sight / out of sight (never narrated) / a start still owed
; but out of sight right now (back in sight: pending again, so a look-away pauses the start instead of cancelling it)
Int Property SC_PENDING = 0 AutoReadOnly
Int Property SC_RUNNING = 1 AutoReadOnly
Int Property SC_HIDDEN = 2 AutoReadOnly
Int Property SC_WAITING_HIDDEN = 3 AutoReadOnly
Int Property SC_SEL_START = 0 AutoReadOnly
Int Property SC_SEL_SWITCH = 1 AutoReadOnly
Int Property SC_SEL_AGAIN = 2 AutoReadOnly
; Heal session (mirrors the torture scene): parallel lists on this quest, one entry per healed actor.
; caster (this quest when none), last time a healing source was working, last narration, last line sent
String Property KEY_HS_TGT = "injury_engine.hs_tgt" AutoReadOnly
String Property KEY_HS_CASTER = "injury_engine.hs_caster" AutoReadOnly
String Property KEY_HS_LAST = "injury_engine.hs_last" AutoReadOnly
String Property KEY_HS_NARR = "injury_engine.hs_narr" AutoReadOnly
String Property KEY_HS_TEXT = "injury_engine.hs_text" AutoReadOnly
String Property KEY_HS_PEND = "injury_engine.hs_pend" AutoReadOnly
; per session: method leg of its healing event id (HealSyncSourceMethod of the source that opened / last refreshed it)
String Property KEY_HS_METH = "injury_engine.hs_meth" AutoReadOnly
; Death lines held by a closed reply gate: parallel lists on this quest (no attacker: this quest itself), sent by
; DeathTick once the gate opens, or as the short-lived event after DEATH_WAIT
String Property KEY_DP_VIC = "injury_engine.dp_vic" AutoReadOnly
String Property KEY_DP_ATT = "injury_engine.dp_att" AutoReadOnly
String Property KEY_DP_TXT = "injury_engine.dp_txt" AutoReadOnly
String Property KEY_DP_SRC = "injury_engine.dp_src" AutoReadOnly
String Property KEY_DP_TIME = "injury_engine.dp_time" AutoReadOnly
Float Property DEATH_WAIT = 1.0 AutoReadOnly

Float Property UNITS_PER_METER = 70.0 AutoReadOnly

; Plugin config (dashboard), refreshed by ApplyPluginConfig. Defaults come from injuries/whipping.json "defaults".
Bool Property require_whip = False Auto Hidden
Bool Property give_gear = True Auto Hidden
; TortureBegins hits "few": a short torture ends after this many strikes (spells: this many seconds of casting)
Int Property few_strikes = 3 Auto Hidden
; Torture panel / TortureBegins: a running torture ends after this many real seconds (0 = only when stopped)
Float Property torture_max_seconds = 180.0 Auto Hidden
; a running torture whose torturer landed no strike within this many real seconds of Begin gives up (0 = never)
Float Property torture_start_seconds = 15.0 Auto Hidden
Float Property hours_per_point = 1.33 Auto Hidden
Bool Property give_healing_hands = True Auto Hidden
Float Property regen_rate = 75.0 Auto Hidden
Bool Property narration_enabled = True Auto Hidden
; Health (real damage) hits: one DirectNarration at most this often, hits in between are short-lived events
Float Property health_narration_cooloff = 6.0 Auto Hidden
Float Property last_health_narration = -1000.0 Auto Hidden
; Killing blows of real damage: narrate the death line (death block of the source's injuries JSON)
; Narration mode per category (injury_engine.narration.*_mode): 0 Direct Narration, 1 Event (short-lived only), 2 Silent
int Property injury_mode = 0 Auto Hidden
int Property healing_mode = 0 Auto Hidden
int Property death_mode = 0 Auto Hidden
int Property torture_mode = 0 Auto Hidden
int Property torture_begin_mode = 0 Auto Hidden ; a running torture begins (Actions.NarrateTorture "begin")
int Property torture_end_mode = 0 Auto Hidden ; a running torture ends (Actions.NarrateTorture "end")
; A pause this long between hits ends the torture (end narration); this often one combined line during it
Float Property torture_maximum_break = 3.0 Auto Hidden
Float Property torture_direct_narration_gap = 6.0 Auto Hidden
; An again line only while hits are still landing: the pair's last hit at most this many seconds ago
Float Property torture_again_recent = 1.0 AutoReadOnly
; Reply gate (ClaimNarration): after a DirectNarration the next automatic one waits until SkyrimNet has spoken
; a reply (an audio line ended at least REPLY_MIN_DELAY after it, speech queue empty), or reply_timeout of silence.
Float Property reply_timeout = 15.0 Auto Hidden
Float Property REPLY_MIN_DELAY = 1.5 AutoReadOnly
; A dead last-narration target opens the gate only after this long (the attacker's own reply may still be coming)
Float Property DEAD_TARGET_GRACE = 3.0 AutoReadOnly
Float Property last_direct_time = -1000.0 Auto Hidden
; Target of the last DirectNarration: once it is dead its reply never comes, so the gate opens (ClaimNarration)
Actor Property last_direct_target = None Auto Hidden
; Set by ClaimNarration while a caller holds the gate; DirectNarrate releases it. Stops two threads sending at once.
Bool narration_claim = False
Float Property narration_max_distance = 15.0 Auto Hidden
Float Property event_ttl = 30.0 Auto Hidden
Bool Property include_sexual_parts = False Auto Hidden
Bool Property verbose_logging = False Auto Hidden

Bool Property dll_ok = False Auto Hidden
; DirectNarration reenters Papyrus; SceneTick ignores nested calls while the outer tick runs.
Bool Property scene_tick_active = False Auto Hidden
Bool Property heal_tick_active = False Auto Hidden
; TakeHits / HitVictims / HitAttackers share one C++ buffer: only one NarrateRealHits drains it at a time.
Bool Property hits_draining = False Auto Hidden
; Same for SyncHealth / TakeSyncEvents -> SyncActors / SyncCasters, and TakeDeaths -> DeathVictims / ... : every
; native call yields, so a second drain between the take and the reads would hand this one another batch's actors.
Bool Property sync_draining = False Auto Hidden
Bool Property deaths_draining = False Auto Hidden
; True while a 0.2 s sync update is already scheduled (RegisterForSingleUpdate replaces a pending one).
Bool Property sync_pending = False Auto Hidden

Function Trace(String func, String msg, Bool notification=False) global
    Debug.Trace("[Injury_Engine_Main] " + func + ": " + msg)
    if notification
        Debug.Notification(msg)
    endif
EndFunction

; "Verbose logging" only. Papyrus builds the arguments even when this returns early, so wrap calls whose
; message is costly (natives, distance, loops) in "if verbose_logging".
Function Verbose(String func, String msg)
    if verbose_logging
        Trace(func, "[v] " + msg)
    endif
EndFunction

; Every DirectNarration goes through here so the exact text sent is in Injury_Engine.log ([hh:mm:ss] torture:direct / heal:direct / health:direct).
; Every DirectNarration (ours and the External API's) also stamps the reply gate, see ClaimNarration.
Function DirectNarrate(String msg, Actor speaker, Actor target, String category = "torture", String session = "start") global
    Trace("DirectNarration", NameOf(speaker) + " -> " + NameOf(target) + ": " + msg)
    Injury_Engine_Main main = Get()
    if main
        main.NoteDirect(target)
    endif
    Injury_Engine_Engine.LogLine(category, "direct", session, msg)
    SkyrimNetApi.DirectNarration(msg, speaker, target)
EndFunction

Float claim_time = -1000.0
Float closed_log_time = -1000.0

Function NoteDirect(Actor target)
    last_direct_time = Utility.GetCurrentRealTime()
    last_direct_target = target
    narration_claim = False
EndFunction

; A claim taken but not used (nothing to send after all).
Function ReleaseNarration()
    narration_claim = False
EndFunction

; Reply gate for every automatic DirectNarration: true when SkyrimNet has answered our last one (an audio line
; ended at least REPLY_MIN_DELAY after it and the speech queue is empty) or nothing was said for reply_timeout.
; The speech queue alone is no signal: it stays empty while the LLM is still generating the reply.
; True also takes the gate: the caller sends (DirectNarrate releases it) or calls ReleaseNarration.
Bool Function ClaimNarration()
    if narration_claim ; test and set with no external call in between: one thread wins
        float t = Utility.GetCurrentRealTime()
        if t >= claim_time && t - claim_time < 2.0
            return false
        endif
        ; a claim older than 2 s was never used: take it over
    endif
    narration_claim = True
    float now = Utility.GetCurrentRealTime()
    claim_time = now
    float since = now - last_direct_time
    if last_direct_time < 0.0 || since < 0.0 ; never narrated, or real time restarted after a load
        return true
    endif
    int queue = SkyrimNetApi.GetSpeechQueueSize()
    float audio = SkyrimNetApi.GetTimeSinceLastAudioEnded() / 1000.0
    String why = ""
    if queue == 0 && audio > 0.0 && audio < since - REPLY_MIN_DELAY
        why = "replied"
    elseif since >= reply_timeout && (audio <= 0.0 || audio >= reply_timeout)
        why = "silence"
    elseif last_direct_target != None && last_direct_target.IsDead() && since >= DEAD_TARGET_GRACE
        why = "target dead" ; the narration asked a now dead actor to reply: no reply comes
    endif
    ; a closed gate is logged at most once a second (SceneTick / DeathTick retry it every 0.2 s)
    if verbose_logging && (why != "" || now - closed_log_time >= 1.0 || now < closed_log_time)
        String result = why
        if why == ""
            result = "closed"
            closed_log_time = now
        endif
        Verbose("ClaimNarration", "since:" + since + " audio_ended:" + audio + " queue:" + queue + " target:" + NameOf(last_direct_target) + " -> " + result)
    endif
    if why == ""
        narration_claim = False
        return false
    endif
    return true
EndFunction

Function ShortEvent(String msg, Actor speaker, Actor target, String category, String eventId, String eventType, int ttlMs, String session = "start") global
    if msg != ""
        Injury_Engine_Engine.LogLine(category, "short", session, msg)
    endif
    SkyrimNetApi.RegisterShortLivedEvent(eventId, eventType, msg, "", ttlMs, speaker, target)
EndFunction

Injury_Engine_Main Function Get() global
    return Game.GetFormFromFile(0x800, "Injury_Engine.esp") as Injury_Engine_Main
EndFunction

; Mod event "Injury_Engine_Torture" for other mods (e.g. SkyrimNet_DOM punishment): every torture batch that landed,
; narrated or silent. Args: Form attacker (None when no attacker), Form victim, String source, Int hits, String cause.
Function NotifyTorture(Actor attacker, Actor victim, String source, Int hits, String cause) global
    if victim == None || hits < 1
        return
    endif
    int handle = ModEvent.Create("Injury_Engine_Torture")
    if handle
        ModEvent.PushForm(handle, attacker)
        ModEvent.PushForm(handle, victim)
        ModEvent.PushString(handle, source)
        ModEvent.PushInt(handle, hits)
        ModEvent.PushString(handle, cause)
        ModEvent.Send(handle)
    endif
EndFunction

; Mod event "Injury_Engine_HealStart": a healing source opened a heal session on target.
; Args: Form caster (None when unknown), Form target, Int source (1 spell, 2 staff, 3 potion, 5 food, 6 werewolf / werebear feeding, HealSyncSourceMethod).
; Sent by NarrateSourceHeal, and by NarrateHealGroup once per target of a grouped cast.
Function NotifyHealStart(Actor caster, Actor target, Int source) global
    if target == None
        return
    endif
    int handle = ModEvent.Create("Injury_Engine_HealStart")
    if handle
        ModEvent.PushForm(handle, caster)
        ModEvent.PushForm(handle, target)
        ModEvent.PushInt(handle, source)
        ModEvent.Send(handle)
    endif
EndFunction

;----------------------------------------------------------------------------------------------------
; Setup
;----------------------------------------------------------------------------------------------------
Function Setup()
    Trace("Setup", "")
    scene_tick_active = False
    heal_tick_active = False
    hits_draining = False
    sync_draining = False
    deaths_draining = False
    sync_pending = False
    ClearSessions()
    if !Setup_CheckLinks()
        return
    endif

    UnRegisterForModEvent("SkyrimNet_OnPluginConfigSaved")
    RegisterForModEvent("SkyrimNet_OnPluginConfigSaved", "OnPluginConfigSaved")
    UnRegisterForModEvent("Injury_Engine_Injury")
    RegisterForModEvent("Injury_Engine_Injury", "OnInjury")
    UnRegisterForModEvent("Injury_Engine_Lash")
    RegisterForModEvent("Injury_Engine_Lash", "OnLashQueue")

    dll_ok = Injury_Engine_Engine.PartName(0) != "" && Injury_Engine_Engine.SourceCount() > 0
    if Injury_Engine_Engine.PartName(0) == ""
        Trace("Setup", "ERROR: Injury_Engine.dll is missing; injuries will not be tracked.", true)
    elseif Injury_Engine_Engine.SourceCount() == 0
        Trace("Setup", "ERROR: no SKSE/Plugins/Injury_Engine/injuries/*.json found; injuries will not be tracked.", true)
    endif
    ApplyPluginConfig()

    GiveGear()
    GiveHealingHands()

    if dll_ok
        StartSync() ; actors loaded from the co-save
    endif
    SkyrimNetApi.RegisterDecorator("injury_engine_injuries", "Injury_Engine_Main", "Injuries_Decorator")

    Injury_Engine_Actions actions = (self as Quest) as Injury_Engine_Actions
    if actions != None
        actions.Setup()
    else
        Trace("Setup", "ERROR: Failed to get Injury_Engine_Actions.", true)
    endif
EndFunction

; Torture pairs and heal sessions are stamped with real time, which starts over with the game process: a session
; saved in an earlier process could never expire. A load starts with no open session (the injuries themselves are
; in the co-save; the next hit or heal opens a new one).
Function ClearSessions()
    StorageUtil.FormListClear(self, KEY_SC_ATT)
    StorageUtil.FormListClear(self, KEY_SC_VIC)
    StorageUtil.StringListClear(self, KEY_SC_SRC)
    StorageUtil.IntListClear(self, KEY_SC_MASK)
    StorageUtil.IntListClear(self, KEY_SC_LEVEL)
    StorageUtil.IntListClear(self, KEY_SC_COUNT)
    StorageUtil.FloatListClear(self, KEY_SC_LAST)
    StorageUtil.FloatListClear(self, KEY_SC_NARR)
    StorageUtil.IntListClear(self, KEY_SC_STATE)
    StorageUtil.IntListClear(self, KEY_SC_SWITCH)
    StorageUtil.StringListClear(self, KEY_SC_CAUSE)
    StorageUtil.FloatListClear(self, KEY_SC_BORN)
    StorageUtil.IntListClear(self, KEY_SC_HOLD)
    StorageUtil.FormListClear(self, KEY_HS_TGT)
    StorageUtil.FormListClear(self, KEY_HS_CASTER)
    StorageUtil.FloatListClear(self, KEY_HS_LAST)
    StorageUtil.FloatListClear(self, KEY_HS_NARR)
    StorageUtil.StringListClear(self, KEY_HS_TEXT)
    StorageUtil.StringListClear(self, KEY_HS_PEND)
    StorageUtil.StringListClear(self, KEY_HS_METH)
    StorageUtil.FormListClear(self, KEY_DP_VIC)
    StorageUtil.FormListClear(self, KEY_DP_ATT)
    StorageUtil.StringListClear(self, KEY_DP_TXT)
    StorageUtil.StringListClear(self, KEY_DP_SRC)
    StorageUtil.FloatListClear(self, KEY_DP_TIME)
EndFunction

Bool Function Setup_CheckLinks()
    Bool links_ok = true
    if PaddedWhip == None
        Trace("Setup_CheckLinks", "ERROR: PaddedWhip is None", true)
        links_ok = false
    endif
    if ImpactSet == None
        Trace("Setup_CheckLinks", "ERROR: ImpactSet is None", true)
        links_ok = false
    endif
    return links_ok
EndFunction

Event OnPluginConfigSaved(string eventName, string strArg, float numArg, Form sender)
    ApplyPluginConfig()
    GiveGear()
    GiveHealingHands()
EndEvent

; "Add gear to player": the padded whip and the torture spells, each only if the player lacks it.
; Turning the setting off never takes anything away.
Function GiveGear()
    Actor player = Game.GetPlayer()
    int have = player.GetItemCount(PaddedWhip)
    if !give_gear
        Trace("GiveGear", "give_gear is off; player has " + have + " whip(s)")
        return
    endif
    if have > 0
        Trace("GiveGear", "player already has " + have + " whip(s); not giving another")
    else
        player.AddItem(PaddedWhip, 1, true)
        Trace("GiveGear", "gave " + PaddedWhip.GetName() + " to player (now " + player.GetItemCount(PaddedWhip) + ")")
    endif
    GiveSpell(player, TortureFlames)
    GiveSpell(player, TortureFrostbite)
    GiveSpell(player, TortureSparks)
EndFunction

Function GiveSpell(Actor player, Spell sp)
    if sp == None
        Trace("GiveSpell", "ERROR: torture spell property is None")
    elseif !player.HasSpell(sp)
        player.AddSpell(sp, false)
        Trace("GiveSpell", "gave " + sp.GetName() + " to player")
    endif
EndFunction

; Turning the setting off never removes the spell (the player may have learned it).
Function GiveHealingHands()
    if !give_healing_hands || HealingHands == None
        return
    endif
    Actor player = Game.GetPlayer()
    if !player.HasSpell(HealingHands)
        player.AddSpell(HealingHands, false)
        Trace("GiveHealingHands", "gave " + HealingHands.GetName() + " to player")
    endif
EndFunction

; injuries/whipping.json "defaults" for a setting the dashboard has not set yet.
Float Function DefaultNumber(String setting, Float fallback)
    return Injury_Engine_Engine.Number(SOURCE_WHIP, "defaults." + setting, fallback)
EndFunction

Bool Function DefaultBool(String setting)
    return Injury_Engine_Engine.Number(SOURCE_WHIP, "defaults." + setting, 1.0) > 0.5
EndFunction

; A narration mode select: "Direct Narration" 0, "Event" 1, "Silent" 2 (anything else: 0).
int Function NarrationMode(String path)
    String v = SkyrimNetApi.GetConfigString(PLUGIN_CONFIG, path, "Direct Narration")
    if v == "Silent"
        return 2
    elseif v == "Event"
        return 1
    endif
    return 0
EndFunction

; Mode for an event kind: "health" injury, "torturing" torture, "death" death, else healing.
int Function ModeOf(String kind)
    if kind == "health"
        return injury_mode
    elseif kind == "torturing"
        return torture_mode
    elseif kind == "death"
        return death_mode
    endif
    return healing_mode
EndFunction

; Direct Narration allowed for kind: narration on and the kind's mode is Direct Narration.
Bool Function DirectAllowed(String kind)
    return narration_enabled && ModeOf(kind) == 0
EndFunction

Function ApplyPluginConfig()
    require_whip = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.action.require_whip", DefaultBool("require_whip"))
    give_gear = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.action.give_to_player", DefaultBool("give_to_player"))
    few_strikes = SkyrimNetApi.GetConfigInt(PLUGIN_CONFIG, "injury_engine.action.few_strikes", DefaultNumber("few_strikes", 3.0) as int)
    torture_max_seconds = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.action.torture_max_seconds", DefaultNumber("torture_max_seconds", 180.0))
    torture_start_seconds = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.action.torture_start_seconds", DefaultNumber("torture_start_seconds", 15.0))
    hours_per_point = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.healing.hours_per_point", DefaultNumber("hours_per_point", 1.33))
    give_healing_hands = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.healing.give_healing_hands", DefaultBool("give_healing_hands"))
    regen_rate = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.healing.regen_rate", DefaultNumber("regen_rate", 75.0))
    narration_enabled = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.narration.enabled", DefaultBool("narration_enabled"))
    health_narration_cooloff = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.health_narration_cooloff", DefaultNumber("health_narration_cooloff", 6.0))
    injury_mode = NarrationMode("injury_engine.narration.injury_mode")
    healing_mode = NarrationMode("injury_engine.narration.healing_mode")
    death_mode = NarrationMode("injury_engine.narration.death_mode")
    torture_mode = NarrationMode("injury_engine.narration.torture_mode")
    torture_begin_mode = NarrationMode("injury_engine.narration.torture_begin_mode")
    torture_end_mode = NarrationMode("injury_engine.narration.torture_end_mode")
    torture_maximum_break = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.torture_maximum_break", DefaultNumber("torture_maximum_break", 3.0))
    torture_direct_narration_gap = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.torture_direct_narration_gap", DefaultNumber("torture_direct_narration_gap", 6.0))
    reply_timeout = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.reply_timeout", DefaultNumber("reply_timeout", 15.0))
    narration_max_distance = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.max_distance", DefaultNumber("narration_max_distance", 15.0))
    event_ttl = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.narration.event_ttl", DefaultNumber("event_ttl", 30.0))
    include_sexual_parts = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.body.include_sexual_parts", DefaultNumber("include_sexual_parts", 0.0) > 0.5)
    Bool show_overlay = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.overlay.enabled", DefaultBool("overlay_enabled"))
    verbose_logging = SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.debug.verbose_logging", false)
    if few_strikes < 1
        few_strikes = 1
    endif
    Injury_Engine_Engine.SetHoursPerPoint(hours_per_point)
    Injury_Engine_Engine.SetRegenRate(regen_rate)
    Injury_Engine_Engine.SetIncludeSexualParts(include_sexual_parts)
    Injury_Engine_Engine.SetTortureBleedout(SkyrimNetApi.GetConfigBool(PLUGIN_CONFIG, "injury_engine.body.torture_bleedout", true))
    Injury_Engine_Engine.SetUncausedMinPercent(SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.body.uncaused_min_percent", 5.0))
    Float soil_chance = SkyrimNetApi.GetConfigFloat(PLUGIN_CONFIG, "injury_engine.death.soil_chance", DefaultNumber("soil_chance", 10.0))
    Injury_Engine_Engine.SetSoilChance(soil_chance)
    Int range_minor = SkyrimNetApi.GetConfigInt(PLUGIN_CONFIG, "injury_engine.ranges.minor_min", DefaultNumber("range_minor", 25.0) as Int)
    Int range_major = SkyrimNetApi.GetConfigInt(PLUGIN_CONFIG, "injury_engine.ranges.major_min", DefaultNumber("range_major", 75.0) as Int)
    Int range_severe = SkyrimNetApi.GetConfigInt(PLUGIN_CONFIG, "injury_engine.ranges.severe_min", DefaultNumber("range_severe", 90.0) as Int)
    Injury_Engine_Engine.SetInjuryRanges(range_minor, range_major, range_severe)
    Verbose("ApplyPluginConfig", "injury ranges minor " + range_minor + " major " + range_major + " severe " + range_severe)
    Injury_Engine_Engine.SetOverlayEnabled(show_overlay)
    Injury_Engine_Engine.SetVerboseLogging(verbose_logging)
    RegisterForSingleUpdateGameTime(hours_per_point) ; healing poll follows the heal rate
    if require_whip_global
        require_whip_global.SetValue(require_whip as Float)
    endif
    Trace("ApplyPluginConfig", "require_whip:" + require_whip + " give_gear:" + give_gear + " few_strikes:" + few_strikes + " torture_max_seconds:" + torture_max_seconds + " torture_start_seconds:" + torture_start_seconds + " hours_per_point:" + hours_per_point \
        + " give_healing_hands:" + give_healing_hands + " regen_rate:" + regen_rate \
        + " narration:" + narration_enabled + " modes injury/heal/death/torture:" + injury_mode + "/" + healing_mode + "/" + death_mode + "/" + torture_mode + " torture begin/end:" + torture_begin_mode + "/" + torture_end_mode + " break:" + torture_maximum_break + " gap:" + torture_direct_narration_gap + " reply_timeout:" + reply_timeout + " max_distance:" + narration_max_distance + " event_ttl:" + event_ttl + " sexual_parts:" + include_sexual_parts + " soil:" + soil_chance + " overlay:" + show_overlay + " verbose:" + verbose_logging)
EndFunction

;----------------------------------------------------------------------------------------------------
; Lashes
;----------------------------------------------------------------------------------------------------

; Scripted strike (LLM action): same decal and sound as a real weapon hit, then OnLash.
; Returns OnLash's hit code.
Int Function Lash(Actor attacker, Actor victim, Bool narrate=True)
    if victim == None
        return -1
    endif
    String node = "NPC Spine2 [Spn2]"
    int nodes = Injury_Engine_Engine.TextCount(SOURCE_WHIP, "action.impact_nodes")
    if nodes > 0
        node = Injury_Engine_Engine.Text(SOURCE_WHIP, "action.impact_nodes." + Utility.RandomInt(0, nodes - 1))
    endif
    ; Pick from the attacker's side toward the victim so the decal lands on the facing skin.
    float dx = 0.0
    float dy = 0.0
    if attacker != None
        dx = victim.GetPositionX() - attacker.GetPositionX()
        dy = victim.GetPositionY() - attacker.GetPositionY()
        float len = Math.sqrt(dx * dx + dy * dy)
        if len > 0.0
            dx = dx / len
            dy = dy / len
        endif
    endif
    ; The flesh impact (IPCT) carries the hit sound.
    if verbose_logging
        Verbose("Lash", NameOf(attacker) + " -> " + victim.GetDisplayName() + " node:" + node + " dir:" + dx + "," + dy \
            + " distance:" + DistanceText(attacker, victim))
    endif
    victim.PlayImpactEffect(ImpactSet, node, dx, dy, 0.0, 128.0)
    return OnLash(attacker, victim, narrate)
EndFunction

; Every strike ends here: the engine damages a random body part, then narrate.
; Returns a hit code (see Injury_Engine_Engine), or -1.
Int Function OnLash(Actor attacker, Actor victim, Bool narrate=True)
    if victim == None || victim.IsDead()
        return -1
    endif
    float health_before = 0.0
    if verbose_logging
        health_before = victim.GetActorValue("Health")
    endif
    int code = Injury_Engine_Engine.Hit(victim, attacker, SOURCE_WHIP)
    if code < 0
        Verbose("OnLash", "Hit returned " + code + " for " + victim.GetDisplayName())
        return code
    endif
    if verbose_logging
        Verbose("OnLash", victim.GetDisplayName() + " code:" + code + " health " + health_before + " -> " + victim.GetActorValue("Health") \
            + " / " + victim.GetBaseActorValue("Health") + " narrate:" + narrate)
    endif
    Trace("OnLash", NameOf(attacker) + " -> " + victim.GetDisplayName() + " part:" + PartsOf(victim, code) + " level:" + LevelOf(code) + " fresh:" + FreshOf(code))
    if narrate
        Injury_Engine_Engine.QueueHit(victim, attacker, code)
        NarrateRealHits()
    else
        NotifyTorture(attacker, victim, SOURCE_WHIP, 1, "")
    endif
    ClearHealBatch(victim) ; pending heals are stale; the next heal is fresh
    StartSync()
    return code
EndFunction

; Hit code fields (see Injury_Engine_Engine).
Bool Function FreshOf(int code) global
    return code / 100000000 > 0
EndFunction

String Function SourceOfCode(int code) global
    return Injury_Engine_Engine.SourceId((code / 1000000) % 100)
EndFunction

int Function MaskOf(int code) global
    return (code % 1000000) / 10
EndFunction

int Function LevelOf(int code) global
    return code % 10
EndFunction

String Function PartsOf(Actor victim, int code) global
    return PartsText(victim, MaskOf(code))
EndFunction

; Real-damage hits (NarrateRealHits): a DirectNarration when the pair is in sight, the reply gate is open and
; health_narration_cooloff has passed, else a short-lived event; no batch.
; Torture hits (whipping, slapping, ...) form one scene of (attacker, victim) pairs, see "Torture scene" below:
;   - a pair's first hit (pending start) or a method change: NarrateHits sends "start" / "switch" as soon as the reply gate
;     (ClaimNarration) is open; until then the pair waits and SceneTick sends it
;   - a hit after that is a short-lived event; every torture_direct_narration_gap seconds, gate open, one combined "again" line
;   - an open pair whose last hit is torture_maximum_break seconds old is dropped with no line (stops "again");
;     pending starts and unsent switches wait for the reply gate up to torture_maximum_break + reply_timeout instead;
;     hidden pairs and pairs whose victim died are not narrated and drop at the break
;   - only pairs in sight of the player are narrated
Function NarrateInjury(Actor attacker, Actor victim, int code, Bool unarmedForm = False)
    NarrateHits(attacker, victim, SourceOfCode(code), MaskOf(code), LevelOf(code), 1, "", unarmedForm)
EndFunction

; NarrateInjury for hits hits of source at once (mask: parts hit, level: the worst).
; cause ("" = none) leads every narration or event sent and replaces our narration.hit.by_* text.
Function NarrateHits(Actor attacker, Actor victim, String source, int part_mask, int level, int hits, String cause, Bool unarmedForm = False)
    Bool noCause = cause != ""
    String msg = CauseText(cause) + Injury_Engine_Engine.HitText(source, attacker, victim, part_mask, level, hits, noCause, unarmedForm)
    String kind = "health"
    if Injury_Engine_Engine.IsTorture(source)
        kind = "torturing"
    endif
    if kind == "health"
        if msg != ""
            Float now = Utility.GetCurrentRealTime()
            Bool cooled = now < last_health_narration || now - last_health_narration >= health_narration_cooloff
            ; only fights in sight are narrated (like torture pairs and deaths); out of sight: the short-lived event
            String failed = ""
            if !DirectAllowed(kind)
                failed = "mode"
            elseif !cooled
                failed = "cooloff"
            elseif !PairVisible(attacker, victim)
                failed = "not visible"
            elseif !ClaimNarration()
                failed = "gate"
            endif
            if failed == ""
                last_health_narration = now
                DirectNarrate(msg, attacker, victim, "health", "start")
            else
                Verbose("NarrateInjury", source + " no DirectNarration: " + failed)
                Trace("NarrateInjury", source + " short-lived event: " + msg)
                RegisterInjuryShortEvent(msg, attacker, victim, kind, source, attacker, victim)
            endif
        endif
        return
    endif
    NotifyTorture(attacker, victim, source, hits, cause)
    Bool visible = PairVisible(attacker, victim)
    int i = SceneFind(attacker, victim)
    String session = "update"
    if i < 0
        session = "start"
        SceneAdd(attacker, victim, source, part_mask, level, hits, cause, visible)
        i = StorageUtil.FormListCount(self, KEY_SC_VIC) - 1
        StartSync()
    else
        SceneUpdate(i, source, part_mask, level, hits, cause, visible)
        StartSync()
    endif
    String phase = ""
    if StorageUtil.IntListGet(self, KEY_SC_STATE, i) == SC_PENDING
        phase = "start"
    elseif StorageUtil.IntListGet(self, KEY_SC_SWITCH, i) == 1
        phase = "switch"
        session = "switch"
    endif
    if msg != ""
        Trace("NarrateInjury", source + " short-lived event: " + msg)
        RegisterInjuryShortEvent(msg, attacker, victim, kind, source, attacker, victim, session)
    endif
    if verbose_logging
        Verbose("NarrateInjury", source + " " + victim.GetDisplayName() + " pair:" + i + " state:" + StorageUtil.IntListGet(self, KEY_SC_STATE, i) \
            + " hits:" + StorageUtil.IntListGet(self, KEY_SC_COUNT, i) + " level:" + level + " " + GateText(victim))
    endif
    ; The start / switch line waits for SkyrimNet's reply to the last narration: while the gate is closed the pair
    ; stays pending (or flagged) and SceneTick sends it once the gate opens.
    if phase == "start" && StorageUtil.IntListGet(self, KEY_SC_HOLD, i) == 1
        Verbose("NarrateInjury", source + " " + NameOf(victim) + " start held for a narration reason")
        phase = "" ; SceneTick sends it once the reason is there or the hold ends
    endif
    if phase != "" && visible && ClaimNarration()
        i = SceneFind(attacker, victim) ; another thread may have changed the lists meanwhile
        if i < 0
            ReleaseNarration()
            return
        endif
        if phase == "start" && StorageUtil.IntListGet(self, KEY_SC_STATE, i) != SC_PENDING
            ReleaseNarration() ; already sent
            return
        elseif phase == "switch" && StorageUtil.IntListGet(self, KEY_SC_SWITCH, i) != 1
            ReleaseNarration()
            return
        endif
        StorageUtil.IntListSet(self, KEY_SC_STATE, i, SC_RUNNING)
        StorageUtil.IntListSet(self, KEY_SC_SWITCH, i, 0)
        int[] picked = Utility.CreateIntArray(1)
        picked[0] = i
        SceneSend(phase, picked, true)
    endif
EndFunction

;----------------------------------------------------------------------------------------------------
; Torture scene: every (attacker, victim) pair torturing right now, narrated together
;----------------------------------------------------------------------------------------------------

; Index of the pair, -1 when it is not in the scene. No attacker is stored as this quest.
Int Function SceneFind(Actor attacker, Actor victim)
    Form att = self
    if attacker != None
        att = attacker
    endif
    int i = StorageUtil.FormListCount(self, KEY_SC_VIC) - 1
    while i >= 0
        if StorageUtil.FormListGet(self, KEY_SC_VIC, i) == victim && StorageUtil.FormListGet(self, KEY_SC_ATT, i) == att
            return i
        endif
        i -= 1
    endwhile
    return -1
EndFunction

Actor Function SceneAttacker(int i)
    return StorageUtil.FormListGet(self, KEY_SC_ATT, i) as Actor
EndFunction

Actor Function SceneVictim(int i)
    return StorageUtil.FormListGet(self, KEY_SC_VIC, i) as Actor
EndFunction

; In sight of the player: the victim and the attacker (if any) are loaded and within the narration distance.
Bool Function PairVisible(Actor attacker, Actor victim)
    if TooFar(victim)
        return false
    endif
    return attacker == None || !TooFar(attacker)
EndFunction

Function SceneAdd(Actor attacker, Actor victim, String source, int mask, int level, int hits, String cause, Bool visible)
    Form att = self
    if attacker != None
        att = attacker
    endif
    int st = SC_PENDING
    if !visible
        st = SC_HIDDEN
    endif
    float now = Utility.GetCurrentRealTime()
    StorageUtil.FormListAdd(self, KEY_SC_ATT, att, true)
    StorageUtil.FormListAdd(self, KEY_SC_VIC, victim, true)
    StorageUtil.StringListAdd(self, KEY_SC_SRC, source, true)
    StorageUtil.IntListAdd(self, KEY_SC_MASK, mask, true)
    StorageUtil.IntListAdd(self, KEY_SC_LEVEL, level, true)
    StorageUtil.IntListAdd(self, KEY_SC_COUNT, hits, true)
    StorageUtil.FloatListAdd(self, KEY_SC_LAST, now, true)
    StorageUtil.FloatListAdd(self, KEY_SC_NARR, now, true)
    StorageUtil.IntListAdd(self, KEY_SC_STATE, st, true)
    StorageUtil.IntListAdd(self, KEY_SC_SWITCH, 0, true)
    StorageUtil.StringListAdd(self, KEY_SC_CAUSE, cause, true)
    StorageUtil.FloatListAdd(self, KEY_SC_BORN, now, true)
    int hold = 0
    if ReasonHeld(victim, att, now, now)
        hold = 1
    endif
    StorageUtil.IntListAdd(self, KEY_SC_HOLD, hold, true)
EndFunction

Function SceneUpdate(int i, String source, int mask, int level, int hits, String cause, Bool visible)
    int st = StorageUtil.IntListGet(self, KEY_SC_STATE, i)
    StorageUtil.FloatListSet(self, KEY_SC_LAST, i, Utility.GetCurrentRealTime())
    StorageUtil.IntListSet(self, KEY_SC_MASK, i, mask)
    StorageUtil.IntListSet(self, KEY_SC_LEVEL, i, level)
    if StorageUtil.StringListGet(self, KEY_SC_SRC, i) != source
        StorageUtil.StringListSet(self, KEY_SC_SRC, i, source)
        StorageUtil.IntListSet(self, KEY_SC_COUNT, i, hits)
        if st == SC_RUNNING
            StorageUtil.IntListSet(self, KEY_SC_SWITCH, i, 1)
        endif
    else
        StorageUtil.IntListSet(self, KEY_SC_COUNT, i, StorageUtil.IntListGet(self, KEY_SC_COUNT, i) + hits)
    endif
    if cause != ""
        StorageUtil.StringListSet(self, KEY_SC_CAUSE, i, cause)
    endif
    SceneSetVisible(i, st, visible)
EndFunction

; Visibility change of pair i (state st): a hidden pair back in sight joins the next combined line with no start line;
; a pending start out of sight waits (SC_WAITING_HIDDEN) and is pending again once back in sight.
Function SceneSetVisible(int i, int st, Bool visible)
    if visible
        if st == SC_HIDDEN
            StorageUtil.IntListSet(self, KEY_SC_STATE, i, SC_RUNNING)
        elseif st == SC_WAITING_HIDDEN
            StorageUtil.IntListSet(self, KEY_SC_STATE, i, SC_PENDING)
        endif
    elseif st == SC_PENDING
        StorageUtil.IntListSet(self, KEY_SC_STATE, i, SC_WAITING_HIDDEN)
    elseif st == SC_RUNNING
        StorageUtil.IntListSet(self, KEY_SC_STATE, i, SC_HIDDEN)
    endif
EndFunction

; Index of the pair (att: the attacker form, this quest when none) at hint, or wherever it moved; -1 when gone.
; Lists shift when another thread removes a pair while this one waits in a native call.
Int Function SceneIndexOf(Form att, Form vic, int hint)
    if hint >= 0 && hint < StorageUtil.FormListCount(self, KEY_SC_VIC) && StorageUtil.FormListGet(self, KEY_SC_VIC, hint) == vic && StorageUtil.FormListGet(self, KEY_SC_ATT, hint) == att
        return hint
    endif
    int i = StorageUtil.FormListCount(self, KEY_SC_VIC) - 1
    while i >= 0
        if StorageUtil.FormListGet(self, KEY_SC_VIC, i) == vic && StorageUtil.FormListGet(self, KEY_SC_ATT, i) == att
            return i
        endif
        i -= 1
    endwhile
    return -1
EndFunction

Function SceneRemove(int i)
    StorageUtil.FormListRemoveAt(self, KEY_SC_ATT, i)
    StorageUtil.FormListRemoveAt(self, KEY_SC_VIC, i)
    StorageUtil.StringListRemoveAt(self, KEY_SC_SRC, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_MASK, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_LEVEL, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_COUNT, i)
    StorageUtil.FloatListRemoveAt(self, KEY_SC_LAST, i)
    StorageUtil.FloatListRemoveAt(self, KEY_SC_NARR, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_STATE, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_SWITCH, i)
    StorageUtil.StringListRemoveAt(self, KEY_SC_CAUSE, i)
    StorageUtil.FloatListRemoveAt(self, KEY_SC_BORN, i)
    StorageUtil.IntListRemoveAt(self, KEY_SC_HOLD, i)
EndFunction

; A stamp (real time) that is not from an earlier game process.
Bool Function StampValid(float stamp, float now)
    return stamp >= 0.0 && stamp <= now + 0.5
EndFunction

; The narration reason another mod set on the victim for this attacker (att: the attacker form, this quest when none),
; "" when there is none, it is stale or it belongs to another torturer.
String Function ReasonFor(Actor victim, Form att, float now)
    if victim == None
        return ""
    endif
    String reason = StorageUtil.GetStringValue(victim, KEY_REASON, "")
    if reason == ""
        return ""
    endif
    float stamp = StorageUtil.GetFloatValue(victim, KEY_REASON_TIME, -1.0)
    if !StampValid(stamp, now) || now - stamp > REASON_FRESH
        return ""
    endif
    Form by = StorageUtil.GetFormValue(victim, KEY_REASON_BY, None)
    if by != None && by != att
        return ""
    endif
    return reason
EndFunction

; True while the pair's start line should wait for a narration reason: one is on its way (KEY_REASON_WAIT), or the
; victim usually gets one (KEY_REASON_EXPECTED) and none was decided for this attacker yet, for REASON_GRACE after
; the pair's first hit (born).
Bool Function ReasonHeld(Actor victim, Form att, float born, float now)
    if victim == None
        return false
    endif
    float wait = StorageUtil.GetFloatValue(victim, KEY_REASON_WAIT, -1.0)
    float clock = Utility.GetCurrentRealTime() ; not now: the caller's stamp may predate a wait set just now
    if wait > clock && wait - clock <= REASON_WAIT_MAX + 1.0
        Form waitBy = StorageUtil.GetFormValue(victim, KEY_REASON_BY, None)
        if waitBy == None || waitBy == att
            return true
        endif
    endif
    if now - born >= REASON_GRACE || now < born
        return false
    endif
    float expected = StorageUtil.GetFloatValue(victim, KEY_REASON_EXPECTED, -1.0)
    if expected <= now || expected - now > 60.0
        return false
    endif
    float stamp = StorageUtil.GetFloatValue(victim, KEY_REASON_TIME, -1.0)
    if StampValid(stamp, now) && now - stamp <= REASON_FRESH
        Form by = StorageUtil.GetFormValue(victim, KEY_REASON_BY, None)
        if by == None || by == att
            return false ; decided for this torturer (a reason, or "" = none)
        endif
    endif
    return true
EndFunction

; The reasons of the picked pairs' victims (each once), appended to a start / switch line.
String Function ReasonsText(Form[] atts, Form[] vics, float now)
    String text = ""
    String[] seen = Utility.CreateStringArray(vics.Length)
    int k = 0
    while k < vics.Length
        String reason = ReasonFor(vics[k] as Actor, atts[k], now)
        if reason != "" && seen.Find(reason) < 0
            seen[k] = reason
            String sentence = CauseText(reason) ; ends in a sentence stop and a space
            text += " " + StringUtil.Substring(sentence, 0, StringUtil.GetLength(sentence) - 1)
        endif
        k += 1
    endwhile
    return text
EndFunction

; Another activity (healing, real damage) took over: drop the victim's torture pairs without a line or memory.
Function ClearTortureScene(Actor victim)
    int dropped = 0
    int i = StorageUtil.FormListCount(self, KEY_SC_VIC) - 1
    while i >= 0
        if SceneVictim(i) == victim
            SceneRemove(i)
            dropped += 1
        endif
        i -= 1
    endwhile
    if dropped > 0 && verbose_logging
        Verbose("ClearTortureScene", NameOf(victim) + " pairs dropped:" + dropped)
    endif
EndFunction

; Does pair i belong to the selection: SC_SEL_START pending starts, SC_SEL_SWITCH method switches, SC_SEL_AGAIN running
; pairs with more than one hit, the last within torture_again_recent. Pending starts and unsent switches are not cut
; off by torture_maximum_break (the reply gate can hold longer; SceneTick drops them after break + reply_timeout); the
; break only ends an open scene's again lines.
Bool Function SceneMatches(int i, int mode, float now)
    int st = StorageUtil.IntListGet(self, KEY_SC_STATE, i)
    float sinceHit = now - StorageUtil.FloatListGet(self, KEY_SC_LAST, i)
    if mode == SC_SEL_START
        return st == SC_PENDING && StorageUtil.IntListGet(self, KEY_SC_HOLD, i) == 0 ; held: waits for a narration reason
    elseif mode == SC_SEL_SWITCH
        return st == SC_RUNNING && StorageUtil.IntListGet(self, KEY_SC_SWITCH, i) == 1
    endif
    if sinceHit >= torture_maximum_break
        return false
    endif
    return sinceHit <= torture_again_recent && st == SC_RUNNING && StorageUtil.IntListGet(self, KEY_SC_SWITCH, i) == 0 && StorageUtil.IntListGet(self, KEY_SC_COUNT, i) >= 2
EndFunction

; Pair i still has an unsent start or switch line (hidden pairs have none: they are not narrated).
Bool Function SceneWaiting(int i)
    int st = StorageUtil.IntListGet(self, KEY_SC_STATE, i)
    return st == SC_PENDING || st == SC_WAITING_HIDDEN || (st == SC_RUNNING && StorageUtil.IntListGet(self, KEY_SC_SWITCH, i) == 1)
EndFunction

; Indices of the pairs of a selection (empty array when none).
Int[] Function SceneSelect(int mode)
    float now = Utility.GetCurrentRealTime()
    int total = StorageUtil.FormListCount(self, KEY_SC_VIC)
    int found = 0
    int i = 0
    while i < total
        if SceneMatches(i, mode, now)
            found += 1
        endif
        i += 1
    endwhile
    int[] picked = Utility.CreateIntArray(found)
    found = 0
    i = 0
    while i < total
        if SceneMatches(i, mode, now)
            picked[found] = i
            found += 1
        endif
        i += 1
    endwhile
    return picked
EndFunction

; The combined line (Injury_Engine_Engine.SceneText) for the pairs picked.
String Function SceneLine(String phase, int[] picked)
    int n = picked.Length
    Form[] attackers = Utility.CreateFormArray(n)
    Form[] victims = Utility.CreateFormArray(n)
    String[] sources = Utility.CreateStringArray(n)
    int[] masks = Utility.CreateIntArray(n)
    int[] levels = Utility.CreateIntArray(n)
    int k = 0
    while k < n
        int i = picked[k]
        attackers[k] = StorageUtil.FormListGet(self, KEY_SC_ATT, i)
        victims[k] = StorageUtil.FormListGet(self, KEY_SC_VIC, i)
        sources[k] = StorageUtil.StringListGet(self, KEY_SC_SRC, i)
        masks[k] = StorageUtil.IntListGet(self, KEY_SC_MASK, i)
        levels[k] = StorageUtil.IntListGet(self, KEY_SC_LEVEL, i)
        k += 1
    endwhile
    return Injury_Engine_Engine.SceneText(phase, attackers, victims, sources, masks, levels)
EndFunction

; Log session type of a scene / heal phase.
String Function SessionOf(String phase) global
    if phase == "again"
        return "update"
    elseif phase == "end"
        return "finish"
    endif
    return phase
EndFunction

; One combined line for the picked pairs. The caller holds the reply gate (ClaimNarration); every way out sends or
; releases it. DirectNarration; if the player is attacker or victim of any pair and purge is true, queued lines are
; cleared first. Narration off: a short-lived event. A cause from External_Damage leads start and switch lines.
Function SceneSend(String phase, int[] picked, Bool purge)
    if picked.Length == 0
        ReleaseNarration()
        return
    endif
    ; The pairs as forms first: SceneText (and every other native) yields, and another thread may remove a pair and
    ; shift the indices meanwhile. After the line is built, each pair is found again by its actors.
    Form[] atts = Utility.CreateFormArray(picked.Length)
    Form[] vics = Utility.CreateFormArray(picked.Length)
    int k = 0
    while k < picked.Length
        atts[k] = StorageUtil.FormListGet(self, KEY_SC_ATT, picked[k])
        vics[k] = StorageUtil.FormListGet(self, KEY_SC_VIC, picked[k])
        k += 1
    endwhile
    String method = StorageUtil.StringListGet(self, KEY_SC_SRC, picked[0])
    String msg = SceneLine(phase, picked)
    Actor player = Game.GetPlayer()
    Bool involved = false
    String cause = ""
    float stamp = Utility.GetCurrentRealTime()
    k = 0
    while k < picked.Length
        involved = involved || atts[k] == player || vics[k] == player
        int j = SceneIndexOf(atts[k], vics[k], picked[k])
        if j >= 0
            String own = StorageUtil.StringListGet(self, KEY_SC_CAUSE, j)
            if own != ""
                if cause == ""
                    cause = own
                endif
                StorageUtil.StringListSet(self, KEY_SC_CAUSE, j, "")
            endif
            StorageUtil.FloatListSet(self, KEY_SC_NARR, j, stamp)
        endif
        k += 1
    endwhile
    msg = CauseText(cause) + msg
    if msg == ""
        ReleaseNarration()
        return
    endif
    if phase == "start" || phase == "switch"
        String reasons = ReasonsText(atts, vics, Utility.GetCurrentRealTime()) ; another mod's narration reason, at the end
        if reasons != ""
            msg += reasons
            Verbose("SceneSend", "narration reason appended:" + reasons)
        endif
    endif
    Actor speaker = atts[0] as Actor ; None when the pair has no attacker (stored as this quest)
    Actor target = vics[0] as Actor
    Trace("SceneSend", phase + " pairs:" + picked.Length + " player:" + involved + ": " + msg)
    if torture_mode == 2
        ReleaseNarration()
    elseif !DirectAllowed("torturing")
        ReleaseNarration()
        if method == ""
            method = SOURCE_WHIP
        endif
        RegisterInjuryShortEvent(msg, speaker, target, "torturing", method, speaker, target, SessionOf(phase))
    else
        if involved && purge
            ; the gate opened (reply heard or silence), so this only drops lines stuck in the queue after a silence
            SkyrimNetApi.PurgeDialogue(true)
        endif
        DirectNarrate(msg, speaker, target, "torture", SessionOf(phase))
    endif
EndFunction

; An again line is due: a running pair still being hit was last narrated torture_direct_narration_gap ago.
Bool Function AgainDue(float now)
    int[] again = SceneSelect(SC_SEL_AGAIN)
    int i = 0
    while i < again.Length
        if now - StorageUtil.FloatListGet(self, KEY_SC_NARR, again[i]) >= torture_direct_narration_gap
            return true
        endif
        i += 1
    endwhile
    return false
EndFunction

; Called by OnUpdate: visibility, then one of switches, new pairs, the periodic line; drop pairs past torture_maximum_break.
Function SceneTick()
    if scene_tick_active
        return
    endif
    int total = StorageUtil.FormListCount(self, KEY_SC_VIC)
    if total == 0
        return
    endif
    scene_tick_active = True
    float now = Utility.GetCurrentRealTime()
    int i = 0
    while i < total
        Form attForm = StorageUtil.FormListGet(self, KEY_SC_ATT, i)
        Actor vic = SceneVictim(i)
        Bool visible = vic != None && !vic.IsDead() && PairVisible(attForm as Actor, vic) ; a dead victim gets no torture line
        int hold = 0
        if StorageUtil.IntListGet(self, KEY_SC_STATE, i) != SC_RUNNING && ReasonHeld(vic, attForm, StorageUtil.FloatListGet(self, KEY_SC_BORN, i), now)
            hold = 1
        endif
        ; IsDead / PairVisible yield: another thread may have removed a pair, so write to wherever this one is now
        int j = SceneIndexOf(attForm, vic, i)
        if j >= 0 && vic != None
            SceneSetVisible(j, StorageUtil.IntListGet(self, KEY_SC_STATE, j), visible)
            if hold != StorageUtil.IntListGet(self, KEY_SC_HOLD, j)
                StorageUtil.IntListSet(self, KEY_SC_HOLD, j, hold)
                Verbose("SceneTick", NameOf(attForm as Actor) + " -> " + NameOf(vic) + " start hold for narration reason:" + hold)
            endif
        endif
        i += 1
    endwhile
    ; At most one line per tick, and only once SkyrimNet has answered the last narration (ClaimNarration):
    ; switches first, then new pairs, then the periodic again line. The rest wait for the next reply.
    if (SceneSelect(SC_SEL_SWITCH).Length > 0 || SceneSelect(SC_SEL_START).Length > 0 || AgainDue(now)) && ClaimNarration()
        int[] switches = SceneSelect(SC_SEL_SWITCH) ; select again: the lists may have changed during the claim
        int[] starts = SceneSelect(SC_SEL_START)
        if switches.Length > 0
            i = 0
            while i < switches.Length
                StorageUtil.IntListSet(self, KEY_SC_SWITCH, switches[i], 0)
                i += 1
            endwhile
            SceneSend("switch", switches, true)
        elseif starts.Length > 0
            i = 0
            while i < starts.Length
                StorageUtil.IntListSet(self, KEY_SC_STATE, starts[i], SC_RUNNING)
                i += 1
            endwhile
            SceneSend("start", starts, true)
        elseif AgainDue(Utility.GetCurrentRealTime())
            SceneSend("again", SceneSelect(SC_SEL_AGAIN), true)
        else
            ReleaseNarration()
        endif
    endif
    total = StorageUtil.FormListCount(self, KEY_SC_VIC)
    i = total - 1
    while i >= 0
        float limit = torture_maximum_break
        if SceneWaiting(i)
            limit += reply_timeout ; a held start / switch line gets one reply timeout more, then it is stale
        endif
        float last = StorageUtil.FloatListGet(self, KEY_SC_LAST, i)
        if now - last >= limit || now < last ; a stamp in the future is from an earlier game process
            SceneRemove(i)
        endif
        i -= 1
    endwhile
    scene_tick_active = False
EndFunction

; A caller's cause as the start of a narration: "" stays "", otherwise it ends in a sentence stop and a space.
String Function CauseText(String cause) global
    if cause == ""
        return ""
    endif
    String last = StringUtil.Substring(cause, StringUtil.GetLength(cause) - 1, 1)
    if last != "." && last != "!" && last != "?"
        cause += "."
    endif
    return cause + " "
EndFunction

; Short-lived event id: kind + method + torturer + victim; re-register overwrites and refreshes TTL.
String Function InjuryShortEventId(String kind, String method, Actor torturer, Actor victim) global
    int tortId = 0
    if torturer != None
        tortId = torturer.GetFormID()
    endif
    int vicId = 0
    if victim != None
        vicId = victim.GetFormID()
    endif
    return kind + "_" + method + "_" + tortId + "_to_" + vicId
EndFunction

String Function InjuryLogCategory(String kind) global
    if kind == "torturing"
        return "torture"
    elseif kind == "healing"
        return "heal"
    endif
    return "health"
EndFunction

Function RegisterInjuryShortEvent(String msg, Actor speaker, Actor target, String kind, String method, Actor torturer, Actor victim, String session = "start")
    if msg == "" || ModeOf(kind) == 2
        return
    endif
    String eventType = "whip_heal"
    if kind == "torturing"
        eventType = "torture_hit"
    elseif kind == "health"
        eventType = "injury_hit"
    endif
    ShortEvent(msg, speaker, target, InjuryLogCategory(kind), InjuryShortEventId(kind, method, torturer, victim), eventType, (event_ttl * 1000.0) as int, session)
EndFunction

String Function HealSyncSourceMethod(int source) global
    if source == 1
        return "spell"
    elseif source == 2
        return "staff"
    elseif source == 3
        return "potion"
    elseif source == 5
        return "food"
    elseif source == 6
        return "feed"
    elseif source == 0
        return "none"
    endif
    return "other"
EndFunction

Bool Function TooFar(Actor akActor)
    return !akActor.Is3DLoaded() || Game.GetPlayer().GetDistance(akActor) > narration_max_distance * UNITS_PER_METER
EndFunction

; Verbose log: why narration is or is not allowed for this actor.
String Function GateText(Actor victim)
    return "narration:" + narration_enabled + " loaded:" + victim.Is3DLoaded() \
        + " distance_m:" + (Game.GetPlayer().GetDistance(victim) / UNITS_PER_METER) + "/" + narration_max_distance \
        + " queue:" + SkyrimNetApi.GetSpeechQueueSize() + " too_far:" + TooFar(victim)
EndFunction

; Verbose log: attacker to victim distance in meters.
String Function DistanceText(Actor attacker, Actor victim)
    if attacker == None
        return "no attacker"
    endif
    return (victim.GetDistance(attacker) / UNITS_PER_METER) + "m"
EndFunction

; Part names of victim's body for a bitmask, e.g. "face,back,left arm" (for the Papyrus log only; narration text comes
; from the DLL). Bit i is part i of the victim's race group (up to 16 parts).
String Function PartsText(Actor victim, int mask) global
    String text = ""
    int i = 0
    while i < 16
        if Math.LogicalAnd(mask, Math.LeftShift(1, i)) != 0
            if text != ""
                text += ","
            endif
            text += Injury_Engine_Engine.PartNameFor(victim, i)
        endif
        i += 1
    endwhile
    return text
EndFunction

; One scripted torture hit of type source (injuries/<source>.json, model "torture"). Whipping is a Lash
; (decal + sound); other types play the type's action.animation event when it has one. Returns the hit code, or -1.
Int Function Torture(Actor attacker, Actor victim, String source, Bool narrate=True)
    if source == SOURCE_WHIP
        return Lash(attacker, victim, narrate)
    endif
    if victim == None || victim.IsDead() || !Injury_Engine_Engine.IsTorture(source)
        return -1
    endif
    String anim = Injury_Engine_Engine.Text(source, "action.animation")
    if anim != "" && attacker != None
        Debug.SendAnimationEvent(attacker, anim)
    endif
    int code = Injury_Engine_Engine.Hit(victim, attacker, source)
    if code < 0
        Verbose("Torture", source + " Hit returned " + code + " for " + victim.GetDisplayName())
        return code
    endif
    Trace("Torture", NameOf(attacker) + " -> " + victim.GetDisplayName() + " " + source + " part:" + PartsOf(victim, code) + " level:" + LevelOf(code) + " fresh:" + FreshOf(code))
    if narrate
        Injury_Engine_Engine.QueueHit(victim, attacker, code)
        NarrateRealHits()
    else
        NotifyTorture(attacker, victim, source, 1, "")
    endif
    ClearHealBatch(victim)
    StartSync()
    return code
EndFunction

;----------------------------------------------------------------------------------------------------
; Game time heals torture points (applied by the DLL on every access); this keeps the sync loop running so
; fully-healed events go out.
;----------------------------------------------------------------------------------------------------
Event OnUpdateGameTime()
    if !dll_ok
        return
    endif
    int tracked = Injury_Engine_Engine.TrackedCount()
    Verbose("OnUpdateGameTime", "tracked:" + tracked + " next in " + hours_per_point + " game hours")
    if tracked > 0
        StartSync()
    endif
    Injury_Engine_Actions actions = (self as Quest) as Injury_Engine_Actions
    if actions != None
        actions.RestoreExpiredTruces() ; Stop_Fighting truces end after TRUCE_HOURS
    endif
    RegisterForSingleUpdateGameTime(hours_per_point)
EndEvent

; A new hit: close the victim's heal session without a line.
Function ClearHealBatch(Actor victim)
    int s = HealFind(victim)
    if s >= 0
        HealRemove(s)
    endif
EndFunction

;----------------------------------------------------------------------------------------------------
; Heal session, mirroring the torture scene: a healing source starting on an actor opens it with a start
; line at once (or once SkyrimNet has answered the last narration, see ClaimNarration); while the source keeps working, one "again" line every torture_direct_narration_gap; after
; torture_maximum_break with no healing it is dropped with no line. Every line is HealMapText: each part's
; torture points at their heal level (high / mid / low). Lines go out like SceneSend.
;----------------------------------------------------------------------------------------------------
int Function HealFind(Actor target)
    int i = StorageUtil.FormListCount(self, KEY_HS_TGT) - 1
    while i >= 0
        if StorageUtil.FormListGet(self, KEY_HS_TGT, i) == target
            return i
        endif
        i -= 1
    endwhile
    return -1
EndFunction

Actor Function HealTarget(int i)
    return StorageUtil.FormListGet(self, KEY_HS_TGT, i) as Actor
EndFunction

Actor Function HealCaster(int i)
    return StorageUtil.FormListGet(self, KEY_HS_CASTER, i) as Actor
EndFunction

; Opens a session for target and sends the start line (lead + heal map) right away. Returns its index.
int Function HealOpen(Actor target, Actor caster, String lead, String method, Bool send = True)
    Form c = caster
    if c == None
        c = self
    endif
    ClearTortureScene(target) ; healing replaces the torture scene silently
    float now = Utility.GetCurrentRealTime()
    StorageUtil.FormListAdd(self, KEY_HS_TGT, target, true)
    StorageUtil.FormListAdd(self, KEY_HS_CASTER, c, true)
    StorageUtil.FloatListAdd(self, KEY_HS_LAST, now, true)
    StorageUtil.FloatListAdd(self, KEY_HS_NARR, now, true)
    StorageUtil.StringListAdd(self, KEY_HS_TEXT, "", true)
    StorageUtil.StringListAdd(self, KEY_HS_PEND, "", true)
    StorageUtil.StringListAdd(self, KEY_HS_METH, method, true)
    int i = StorageUtil.FormListCount(self, KEY_HS_TGT) - 1
    if send
        HealSend("start", i, lead)
    else
        ; a group line already told it: "again" lines wait for the heal map to change
        StorageUtil.StringListSet(self, KEY_HS_TEXT, i, Injury_Engine_Engine.HealMapText(target))
    endif
    StartSync()
    return i
EndFunction

Function HealRemove(int i)
    StorageUtil.FormListRemoveAt(self, KEY_HS_TGT, i)
    StorageUtil.FormListRemoveAt(self, KEY_HS_CASTER, i)
    StorageUtil.FloatListRemoveAt(self, KEY_HS_LAST, i)
    StorageUtil.FloatListRemoveAt(self, KEY_HS_NARR, i)
    StorageUtil.StringListRemoveAt(self, KEY_HS_TEXT, i)
    StorageUtil.StringListRemoveAt(self, KEY_HS_PEND, i)
    StorageUtil.StringListRemoveAt(self, KEY_HS_METH, i)
EndFunction

; A healing source working on an open session again: refresh its time, caster and event method.
Function HealRefresh(int s, Actor caster, String method)
    StorageUtil.FloatListSet(self, KEY_HS_LAST, s, Utility.GetCurrentRealTime())
    StorageUtil.StringListSet(self, KEY_HS_METH, s, method)
    if caster != None
        StorageUtil.FormListSet(self, KEY_HS_CASTER, s, caster)
    endif
EndFunction

String Function JoinText(String a, String b) global
    if a == ""
        return b
    elseif b == ""
        return a
    endif
    return a + " " + b
EndFunction

; One heal line for session i: lead (source text, start only) + the heal map. An "again" line equal to the last
; line sent is skipped. Out of sight: nothing. Narration off: a short-lived event with one id per (caster, target).
; Otherwise DirectNarration once SkyrimNet has answered the last narration (ClaimNarration; player involved: queued
; lines are purged first). Gate closed: a start line waits in KEY_HS_PEND for HealTick, an again line is skipped.
Function HealSend(String phase, int i, String lead)
    Actor target = HealTarget(i)
    Actor caster = HealCaster(i)
    if target == None || healing_mode == 2
        return
    endif
    if !PairVisible(caster, target)
        Verbose("HealSend", phase + " " + target.GetDisplayName() + " out of sight")
        return
    endif
    Bool direct = DirectAllowed("healing")
    ; PairVisible, ClaimNarration and HealMapText yield: another thread may add or remove sessions meanwhile, so
    ; every write below finds this session again first (an index from before a yield may name another session)
    if direct && !ClaimNarration()
        i = HealFind(target)
        if phase == "start" && i >= 0
            StorageUtil.StringListSet(self, KEY_HS_PEND, i, lead)
            Verbose("HealSend", "start of " + target.GetDisplayName() + " waits for a reply")
        endif
        return
    endif
    String map = Injury_Engine_Engine.HealMapText(target)
    i = HealFind(target)
    if i < 0
        if direct
            ReleaseNarration()
        endif
        return
    endif
    StorageUtil.StringListSet(self, KEY_HS_PEND, i, "")
    if phase == "again" && map == StorageUtil.StringListGet(self, KEY_HS_TEXT, i)
        if direct
            ReleaseNarration()
        endif
        return
    endif
    String method = StorageUtil.StringListGet(self, KEY_HS_METH, i)
    StorageUtil.StringListSet(self, KEY_HS_TEXT, i, map)
    StorageUtil.FloatListSet(self, KEY_HS_NARR, i, Utility.GetCurrentRealTime())
    String msg = JoinText(lead, map)
    if msg == ""
        if direct
            ReleaseNarration()
        endif
        return
    endif
    Actor toward = caster
    if caster == target
        toward = None
    endif
    Actor player = Game.GetPlayer()
    Trace("HealSend", phase + " " + target.GetDisplayName() + " caster:" + NameOf(caster) + ": " + msg)
    if !direct
        RegisterInjuryShortEvent(msg, target, toward, "healing", method, caster, target, SessionOf(phase))
    else
        if target == player || caster == player
            SkyrimNetApi.PurgeDialogue(true)
        endif
        DirectNarrate(msg, target, toward, "heal", SessionOf(phase))
    endif
EndFunction

; Called by OnUpdate: refresh sessions whose source is still working, drop those idle for torture_maximum_break
; (or healed / dead) with no line, and send the periodic line while healing is still going on.
Function HealTick()
    if heal_tick_active
        return
    endif
    int i = StorageUtil.FormListCount(self, KEY_HS_TGT) - 1
    if i < 0
        return
    endif
    heal_tick_active = True
    float now = Utility.GetCurrentRealTime()
    while i >= 0
        Actor target = HealTarget(i)
        Bool healing = target != None && Injury_Engine_Engine.IsHealing(target)
        Bool dead = target == None || target.IsDead()
        ; IsHealing / IsDead yield: another thread may have removed a session, so use wherever this one is now
        int j = i
        if target != None
            j = HealFind(target)
        endif
        if j >= 0
            if healing
                StorageUtil.FloatListSet(self, KEY_HS_LAST, j, now)
            endif
            String pend = StorageUtil.StringListGet(self, KEY_HS_PEND, j)
            float last = StorageUtil.FloatListGet(self, KEY_HS_LAST, j)
            float limit = torture_maximum_break
            if pend != ""
                limit += reply_timeout ; a held start line gets one reply timeout more, as in SceneTick
            endif
            if dead || now - last >= limit || now < last ; a stamp in the future is from an earlier game process
                HealRemove(j)
            elseif pend != ""
                HealSend("start", j, pend) ; the start line held back until SkyrimNet answered
            elseif now - last <= torture_again_recent && now - StorageUtil.FloatListGet(self, KEY_HS_NARR, j) >= torture_direct_narration_gap
                HealSend("again", j, "")
            endif
        endif
        i -= 1
    endwhile
    heal_tick_active = False
EndFunction

;----------------------------------------------------------------------------------------------------
; Health sync: wounds hold health down, healing above that converts back into points
; (Injury_Engine_Engine.SyncHealth). Runs every 0.2 s while any actor is tracked.
; Real (non-whip) damage reaches Papyrus as queued hits (TakeHits) plus the mod event
; "Injury_Engine_Injury", which starts this loop.
;----------------------------------------------------------------------------------------------------
Int Property HEAL_START = 0 AutoReadOnly
Int Property HEAL_PAIN_GONE = 1 AutoReadOnly
Int Property HEAL_FULL = 2 AutoReadOnly
Int Property HEAL_STOPPED = 3 AutoReadOnly
Int Property HEAL_SOURCE_FOOD = 5 AutoReadOnly ; SyncHealth source: food or ingredient (eaten by the healed actor, no caster)
Int Property HEAL_SOURCE_FEED = 6 AutoReadOnly ; SyncHealth source: a werewolf / werebear feeding (healed itself, no caster)
Int Property HEAL_SOURCE_NONE = 0 AutoReadOnly ; SyncHealth source: no healing source (natural healing)

Float Property SYNC_INTERVAL = 0.2 AutoReadOnly

; Schedules the 0.2 s sync loop once; a second call while one is pending does not reset the timer.
Function StartSync()
    if !dll_ok || sync_pending
        return
    endif
    sync_pending = True
    RegisterForSingleUpdate(SYNC_INTERVAL)
EndFunction

; Narrates one SyncHealth / TakeSyncEvents batch. The caller holds sync_draining.
Function NarrateSyncCodes(int[] codes)
    if codes.Length == 0
        return
    endif
    Actor[] targets = Injury_Engine_Engine.SyncActors()
    Actor[] casters = Injury_Engine_Engine.SyncCasters()
    int count = codes.Length
    if targets.Length < count
        count = targets.Length
    endif
    if casters.Length < count
        count = casters.Length
    endif
    if count == 0
        return
    endif
    ; Heal starts of one cast (same caster, healing source and item, two or more targets) are one line naming
    ; everyone. No caster (potions, ability effects): never grouped, the casts are unrelated.
    Bool[] done = Utility.CreateBoolArray(count)
    int i = 0
    while i < count
        int source = (codes[i] / 1000) % 10
        if !done[i] && casters[i] != None && targets[i] != None && codes[i] / 10000 == HEAL_START && source != HEAL_SOURCE_NONE && source != HEAL_SOURCE_FOOD && source != HEAL_SOURCE_FEED
            int n = 1
            int j = i + 1
            while j < count
                if !done[j] && SameHealCast(codes, casters, targets, i, j)
                    n += 1
                endif
                j += 1
            endwhile
            if n > 1
                Form[] group = Utility.CreateFormArray(n)
                Bool[] member = Utility.CreateBoolArray(count)
                group[0] = targets[i]
                member[i] = True
                n = 1
                j = i + 1
                while j < count
                    if !done[j] && SameHealCast(codes, casters, targets, i, j)
                        group[n] = targets[j]
                        member[j] = True
                        n += 1
                    endif
                    j += 1
                endwhile
                if NarrateHealGroup(casters[i], source, group)
                    j = 0
                    while j < count
                        if member[j]
                            done[j] = True
                        endif
                        j += 1
                    endwhile
                endif
            endif
        endif
        i += 1
    endwhile
    i = 0
    while i < count
        if !done[i]
            NarrateSourceHeal(codes[i] / 10000, (codes[i] / 1000) % 10, codes[i] % 1000, casters[i], targets[i])
        endif
        i += 1
    endwhile
EndFunction

; True when heal start j belongs to the same cast as heal start i (same caster, healing source and item).
Bool Function SameHealCast(int[] codes, Actor[] casters, Actor[] targets, int i, int j)
    return codes[j] / 10000 == HEAL_START && (codes[j] / 1000) % 10 == (codes[i] / 1000) % 10 && casters[j] == casters[i] && targets[j] != None \
        && Injury_Engine_Engine.HealItem(targets[j]) == Injury_Engine_Engine.HealItem(targets[i])
EndFunction

; One cast healed several actors: a single short-lived event and (gate open, in sight) a single DirectNarration
; naming all of them, instead of one line per target that the reply gate would let only the first one through.
; Each target still gets a silent heal session (HealTick) and the external HealStart event.
; Returns False (nothing done) when there is no group text: the caller then narrates each target on its own.
Bool Function NarrateHealGroup(Actor caster, int source, Form[] group)
    String msg = Injury_Engine_Engine.SourceHealGroupText(source, caster, group)
    Actor first = group[0] as Actor
    if msg == "" || first == None
        return False
    endif
    Actor toward = None
    if caster != first
        toward = caster
    endif
    Trace("NarrateHealGroup", "source:" + source + " caster:" + NameOf(caster) + " targets:" + group.Length + ": " + msg)
    String method = HealSyncSourceMethod(source)
    RegisterInjuryShortEvent(msg, first, toward, "healing", method, caster, first)
    Bool playerInvolved = caster == Game.GetPlayer()
    int k = 0
    while k < group.Length
        Actor t = group[k] as Actor
        if t == Game.GetPlayer()
            playerInvolved = True
        endif
        NotifyHealStart(caster, t, source)
        int s = HealFind(t)
        if s >= 0
            HealRefresh(s, caster, method)
        else
            HealOpen(t, caster, "", method, False)
        endif
        k += 1
    endwhile
    if healing_mode == 2 || !DirectAllowed("healing") || !PairVisible(caster, first)
        return True
    endif
    if !ClaimNarration()
        ; like HealSend: the group line waits in the first target's session for HealTick (the event is out already)
        int s = HealFind(first)
        if s >= 0
            StorageUtil.StringListSet(self, KEY_HS_PEND, s, msg)
        endif
        Verbose("NarrateHealGroup", "gate closed, the group line waits for a reply")
        return True
    endif
    if playerInvolved
        SkyrimNetApi.PurgeDialogue(true)
    endif
    DirectNarrate(msg, first, toward, "heal", "start")
    return True
EndFunction

; One drain at a time (sync_draining, like hits_draining): a call while one runs returns, the running drain takes
; the events.
Function ProcessSyncEventBatch()
    if sync_draining
        return
    endif
    sync_draining = True
    int[] codes = Injury_Engine_Engine.TakeSyncEvents()
    while codes.Length > 0
        NarrateSyncCodes(codes)
        codes = Injury_Engine_Engine.TakeSyncEvents()
    endwhile
    sync_draining = False
EndFunction

Function DrainInjuryQueues()
    NarrateDeaths()
    NarrateRealHits()
    ProcessSyncEventBatch()
EndFunction

; A torture slot runs this torturer (its in_action flag may have been lost; the slot is the truth).
Bool Function IsSlotTorturer(Actor a)
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    return t != None && t.IsTorturing(a)
EndFunction

; Whip lashes of running tortures: the DLL strike chain queues one on each swing's HitFrame (Engine.StartStrikes).
; A lash whose attacker is no longer in its torture (Stop during the swing) is dropped.
Event OnLashQueue(string eventName, string strArg, float numArg, Form sender)
    Actor[] pairs = Injury_Engine_Engine.TakeLashes()
    int i = 0
    while i + 1 < pairs.Length
        Actor attacker = pairs[i]
        Actor victim = pairs[i + 1]
        if attacker != None && victim != None && (StorageUtil.GetIntValue(attacker, KEY_IN_ACTION) == 1 || IsSlotTorturer(attacker))
            StorageUtil.SetFloatValue(attacker, KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())
            Lash(attacker, victim)
        endif
        i += 2
    endwhile
EndEvent

Event OnInjury(string eventName, string strArg, float numArg, Form sender)
    Verbose("OnInjury", "injury/heal queued, draining")
    DrainInjuryQueues()
    StartSync()
EndEvent

Event OnUpdate()
    sync_pending = False
    NarrateDeaths()
    DeathTick()
    NarrateRealHits()
    SceneTick()
    ; SyncHealth also takes the queued sync events: skip this tick's sync while another thread drains them (the
    ; next tick is 0.2 s away)
    if !sync_draining
        sync_draining = True
        int[] codes = Injury_Engine_Engine.SyncHealth()
        while codes.Length > 0
            NarrateSyncCodes(codes)
            codes = Injury_Engine_Engine.TakeSyncEvents()
        endwhile
        sync_draining = False
    endif
    HealTick()
    if Injury_Engine_Engine.TrackedCount() > 0 || StorageUtil.FormListCount(self, KEY_SC_VIC) > 0 || StorageUtil.FormListCount(self, KEY_HS_TGT) > 0 \
        || StorageUtil.FormListCount(self, KEY_DP_VIC) > 0
        sync_pending = True
        RegisterForSingleUpdate(SYNC_INTERVAL)
    else
        Verbose("OnUpdate", "nothing tracked, sync loop stops")
    endif
EndEvent

; Killing blows queued by the DLL (a death soon after a real hit): one death line each. In sight with narration on:
; DirectNarration (once per death, no cooloff) when SkyrimNet has answered the last narration (ClaimNarration);
; a closed gate holds the line up to DEATH_WAIT (DeathTick retries it), then it becomes the short-lived event.
; Out of sight or mode Event: the short-lived injury_death event; Silent: nothing.
; One drain at a time (deaths_draining): a call while one runs returns, the running drain takes the deaths.
Function NarrateDeaths()
    if deaths_draining
        return
    endif
    deaths_draining = True
    String[] texts = Injury_Engine_Engine.TakeDeaths()
    while texts.Length > 0
        NarrateDeathBatch(texts)
        texts = Injury_Engine_Engine.TakeDeaths()
    endwhile
    deaths_draining = False
EndFunction

; One TakeDeaths batch. The caller holds deaths_draining.
Function NarrateDeathBatch(String[] texts)
    Actor[] victims = Injury_Engine_Engine.DeathVictims()
    Actor[] attackers = Injury_Engine_Engine.DeathAttackers()
    String[] sources = Injury_Engine_Engine.DeathSources()
    int i = 0
    while i < texts.Length && i < victims.Length && i < attackers.Length && i < sources.Length
        Actor victim = victims[i]
        if victim != None && death_mode != 2 && texts[i] != ""
            ClearTortureScene(victim)
            ClearHealBatch(victim)
            if !DirectAllowed("death")
                Verbose("NarrateDeaths", NameOf(victim) + " no DirectNarration: mode")
                DeathEvent(texts[i], attackers[i], victim, sources[i])
            elseif !PairVisible(attackers[i], victim)
                Verbose("NarrateDeaths", NameOf(victim) + " no DirectNarration: not visible")
                DeathEvent(texts[i], attackers[i], victim, sources[i])
            elseif ClaimNarration()
                DirectNarrate(texts[i], attackers[i], victim, "health", "death")
            else
                DeathHold(texts[i], attackers[i], victim, sources[i])
            endif
        endif
        i += 1
    endwhile
EndFunction

Function DeathEvent(String text, Actor attacker, Actor victim, String source)
    Trace("NarrateDeaths", source + " short-lived event: " + text)
    ShortEvent(text, attacker, victim, "health", InjuryShortEventId("death", source, attacker, victim), "injury_death", (event_ttl * 1000.0) as int, "death")
EndFunction

; The reply gate is closed: hold the death line for DeathTick.
Function DeathHold(String text, Actor attacker, Actor victim, String source)
    Form att = self
    if attacker != None
        att = attacker
    endif
    StorageUtil.FormListAdd(self, KEY_DP_VIC, victim, true)
    StorageUtil.FormListAdd(self, KEY_DP_ATT, att, true)
    StorageUtil.StringListAdd(self, KEY_DP_TXT, text, true)
    StorageUtil.StringListAdd(self, KEY_DP_SRC, source, true)
    StorageUtil.FloatListAdd(self, KEY_DP_TIME, Utility.GetCurrentRealTime(), true)
    Verbose("NarrateDeaths", NameOf(victim) + " gate closed, death pending")
    StartSync()
EndFunction

Function DeathRemove(int i)
    StorageUtil.FormListRemoveAt(self, KEY_DP_VIC, i)
    StorageUtil.FormListRemoveAt(self, KEY_DP_ATT, i)
    StorageUtil.StringListRemoveAt(self, KEY_DP_TXT, i)
    StorageUtil.StringListRemoveAt(self, KEY_DP_SRC, i)
    StorageUtil.FloatListRemoveAt(self, KEY_DP_TIME, i)
EndFunction

; Held death lines (from OnUpdate): the oldest goes out as DirectNarration once the gate opens (one per tick);
; any held longer than DEATH_WAIT becomes the short-lived event.
Function DeathTick()
    int n = StorageUtil.FormListCount(self, KEY_DP_VIC)
    if n == 0
        return
    endif
    float now = Utility.GetCurrentRealTime()
    int i = n - 1
    while i >= 0
        float held = now - StorageUtil.FloatListGet(self, KEY_DP_TIME, i)
        if held >= DEATH_WAIT || held < 0.0
            Actor victim = StorageUtil.FormListGet(self, KEY_DP_VIC, i) as Actor
            Verbose("NarrateDeaths", NameOf(victim) + " death timed out -> event")
            DeathEvent(StorageUtil.StringListGet(self, KEY_DP_TXT, i), StorageUtil.FormListGet(self, KEY_DP_ATT, i) as Actor, victim, StorageUtil.StringListGet(self, KEY_DP_SRC, i))
            DeathRemove(i)
        endif
        i -= 1
    endwhile
    if StorageUtil.FormListCount(self, KEY_DP_VIC) > 0 && ClaimNarration()
        if StorageUtil.FormListCount(self, KEY_DP_VIC) == 0 ; another thread took it meanwhile
            ReleaseNarration()
            return
        endif
        String text = StorageUtil.StringListGet(self, KEY_DP_TXT, 0)
        Actor attacker = StorageUtil.FormListGet(self, KEY_DP_ATT, 0) as Actor
        Actor victim = StorageUtil.FormListGet(self, KEY_DP_VIC, 0) as Actor
        DeathRemove(0)
        DirectNarrate(text, attacker, victim, "health", "death")
    endif
EndFunction

; Hits queued by the damage hooks (real damage and hooked torture): narrate like lashes.
; One drain at a time (hits_draining); a call while one runs returns, the running drain takes its hits.
Function NarrateRealHits()
    if hits_draining
        return
    endif
    hits_draining = True
    int[] codes = Injury_Engine_Engine.TakeHits()
    while codes.Length > 0
        Actor[] victims = Injury_Engine_Engine.HitVictims()
        Actor[] attackers = Injury_Engine_Engine.HitAttackers()
        bool[] unarmed = Utility.CreateBoolArray(codes.Length)
        int[] counts = Utility.CreateIntArray(codes.Length)
        int i = 0
        while i < codes.Length
            unarmed[i] = Injury_Engine_Engine.HitUnarmed(i)
            counts[i] = Injury_Engine_Engine.HitCount(i)
            i += 1
        endwhile
        i = 0
        while i < codes.Length && i < victims.Length && i < attackers.Length
            if victims[i] != None && victims[i].IsDead()
                Trace("NarrateRealHits", NameOf(victims[i]) + " is dead, hit not narrated (the death line covers it)")
            elseif victims[i] != None
                Trace("NarrateRealHits", NameOf(attackers[i]) + " -> " + NameOf(victims[i]) + " " + SourceOfCode(codes[i]) + " part:" + PartsOf(victims[i], codes[i]) \
                    + " level:" + LevelOf(codes[i]) + " fresh:" + FreshOf(codes[i]) + " hits:" + counts[i])
                NarrateHits(attackers[i], victims[i], SourceOfCode(codes[i]), MaskOf(codes[i]), LevelOf(codes[i]), counts[i], "", unarmed[i])
                ClearHealBatch(victims[i])
                if !Injury_Engine_Engine.IsTorture(SourceOfCode(codes[i]))
                    ClearTortureScene(victims[i]) ; real damage replaces the torture scene silently
                endif
            endif
            i += 1
        endwhile
        codes = Injury_Engine_Engine.TakeHits()
    endwhile
    hits_draining = False
EndFunction

; Every sync event is a short-lived event. Heal start (a healing source) also opens the target's heal session with
; its start line at once; the session ends on its own (HealTick). The healed actor speaks, toward the caster.
Function NarrateSourceHeal(int kind, int source, int percent, Actor caster, Actor target)
    if target == None
        return
    endif
    String msg = Injury_Engine_Engine.SourceHealText(kind, source, percent, caster, target)
    if msg == ""
        return
    endif
    Actor toward = None
    if caster != target
        toward = caster
    endif
    if verbose_logging
        Verbose("NarrateSourceHeal", target.GetDisplayName() + " kind:" + kind + " source:" + source + " percent:" + percent \
            + " caster:" + NameOf(caster) + " session:" + HealFind(target) + " " + GateText(target))
    endif
    String method = HealSyncSourceMethod(source)
    Trace("NarrateSourceHeal", "short-lived kind:" + kind + " source:" + source + ": " + msg)
    RegisterInjuryShortEvent(msg, target, toward, "healing", method, caster, target)
    if source == HEAL_SOURCE_NONE || kind != HEAL_START
        return
    endif
    NotifyHealStart(caster, target, source)
    int s = HealFind(target)
    if s >= 0
        HealRefresh(s, caster, method)
        return
    endif
    HealOpen(target, caster, msg, method)
EndFunction

String Function NameOf(Actor akActor) global
    if akActor == None
        return "Someone"
    endif
    return akActor.GetDisplayName()
EndFunction

;----------------------------------------------------------------------------------------------------
; Decorator injury_engine_injuries(uuid): Injury_Engine_Engine.GetStateJson
;   {"sources":[{"id","looks_heading","feels_intro","feels_outro","parts":[{"part","region","stage","look","feel"}]}]}
;----------------------------------------------------------------------------------------------------
String Function Injuries_Decorator(Actor akActor) global
    return Injury_Engine_Engine.GetStateJson(akActor)  ; None: {"sources":[]}
EndFunction

;----------------------------------------------------------------------------------------------------
; External API (soft dependency, e.g. SkyrimNet_SexLab Force / Aid). Call the globals; no quest lookup needed.
;----------------------------------------------------------------------------------------------------

; Preferred damage API. Always applies damage_amount hits of damage_type (injuries/<type>.json; a torture type,
; or real damage for a health-only type) on body_part (part name or region, "" = random; ignored for real damage).
; narrate True: the usual torture narration rules (NarrateInjury: a narration or a short-lived event), with cause
;   ("Bob yanks Nina off her feet") leading the text in place of our own "as Bob ..." / "by the fall".
;   Real damage is narrated as any real hit; cause alone becomes a short-lived event of its own.
; narrate False: silent (no narration, no event). A killing blow is still narrated (a death is its own event).
; Returns the last hit code (torture) or the source index (real damage), or -1.
Int Function External_Damage(Actor attacker, Actor victim, String cause = "", String body_part = "", String damage_type = "whipping", Int damage_amount = 1, Bool narrate = True) global
    Injury_Engine_Main main = Get()
    if main == None || victim == None || victim.IsDead()
        return -1
    endif
    if damage_amount < 1
        damage_amount = 1
    endif
    if Injury_Engine_Engine.IsTorture(damage_type)
        return main.Damage(attacker, victim, cause, damage_type, damage_amount, body_part, narrate)
    endif
    if !Injury_Engine_Engine.HasHealth(damage_type)
        Trace("External_Damage", "unknown injury type: " + damage_type)
        return -1
    endif
    int source = -1
    if narrate
        source = Injury_Engine_Engine.RealHit(victim, attacker, damage_type, damage_amount)
    else
        source = Injury_Engine_Engine.RealHitQuiet(victim, attacker, damage_type, damage_amount)
    endif
    Trace("External_Damage", NameOf(attacker) + " -> " + NameOf(victim) + " " + damage_type + " real points:" + damage_amount + " source:" + source + " narrate:" + narrate)
    if narrate && cause != "" && main.ModeOf("health") != 2
        ; its own id: the hit's event (health_<type>_...) must not overwrite it, nor it the hit's
        ShortEvent(cause, attacker, victim, "health", InjuryShortEventId("cause", damage_type, attacker, victim), "injury_hit", (main.event_ttl * 1000.0) as int)
    endif
    return source
EndFunction

; External_Damage for a torture type, silent, that returns the feeling text instead of a hit code: the hits land
; (damage_amount hits of damage_type on body_part, "" = random), nothing is narrated and no event is sent, and the
; text the victim's injuries would have been narrated with is returned for the caller to narrate itself
; ("Nina's nipples throb in tight, bruised points. ..."). attacker may be None.
; Returns "" on failure (Injury Engine not ready, victim None or dead, not a torture type, no hit landed).
String Function External_TortureText(Actor attacker, Actor victim, String damage_type, String body_part = "", Int damage_amount = 1) global
    Injury_Engine_Main main = Get()
    if main == None || victim == None || victim.IsDead() || !Injury_Engine_Engine.IsTorture(damage_type)
        return ""
    endif
    return main.TortureText(attacker, victim, damage_type, body_part, damage_amount)
EndFunction

; Older API; use External_Damage.
; count whip hits on part (part name or region, "" = random; see Injury_Engine_Engine.PartIndex).
; narrate: one DirectNarration of text plus the injury text (text alone while narration is off), so the
; caller's line is never lost. Returns the last hit code, or -1.
Int Function External_Strike(Actor attacker, Actor victim, String text, Int count = 1, String part = "", Bool narrate = True) global
    Injury_Engine_Main main = Get()
    if main == None || victim == None || victim.IsDead()
        return -1
    endif
    return main.Strike(attacker, victim, text, count, part, narrate, main.SOURCE_WHIP)
EndFunction

; Older API; use External_Damage.
; External_Strike for any torture type: "whipping", "pinching", "slapping", "pulling", "punching", "fire", "frost",
; "shock", "falling", or a torture file another mod adds (see Injury_Engine_Engine.IsTorture).
; Returns the last hit code, or -1 (also for an unknown type).
Int Function External_Torture(Actor attacker, Actor victim, String text, String type, Int count = 1, String part = "", Bool narrate = True) global
    return External_Injure(attacker, victim, text, type, count, part, narrate, True)
EndFunction

; Older API; use External_Damage.
; Any injury type by file id (injuries/<type>.json, including files other mods add).
; torture True: count torture hits (External_Torture); the type needs a torture model ("torture" or "both").
;   Returns the last hit code, or -1.
; torture False: count real damage points (can kill); the type needs a health model ("health" or "both", e.g.
;   "falling"). part is ignored (real damage picks its part like an attack). The hit is narrated like any real hit
;   (NarrateRealHits); narrate only sends text, if any. Returns the source index, or -1.
Int Function External_Injure(Actor attacker, Actor victim, String text, String type, Int count = 1, String part = "", Bool narrate = True, Bool torture = True) global
    Injury_Engine_Main main = Get()
    if main == None || victim == None || victim.IsDead()
        return -1
    endif
    if torture
        if !Injury_Engine_Engine.IsTorture(type)
            Trace("External_Injure", "not a torture type: " + type)
            return -1
        endif
        return main.Strike(attacker, victim, text, count, part, narrate, type)
    endif
    if !Injury_Engine_Engine.HasHealth(type)
        Trace("External_Injure", "no health model: " + type)
        return -1
    endif
    if count < 1
        count = 1
    endif
    int source = Injury_Engine_Engine.RealHit(victim, attacker, type, count)
    Trace("External_Injure", NameOf(attacker) + " -> " + NameOf(victim) + " " + type + " real points:" + count + " source:" + source)
    if narrate && text != ""
        DirectNarrate(text, attacker, victim, "health")
    endif
    return source
EndFunction

; A heal of health points worth on part ("" = any). The heal narration follows through the usual sync;
; narrate sends text now. Returns whip points healed, or -1.
Int Function External_Heal(Actor caster, Actor target, String text, Float health, String part = "", Bool narrate = True) global
    Injury_Engine_Main main = Get()
    if main == None || target == None
        return -1
    endif
    int healed = Injury_Engine_Engine.HealPart(target, Injury_Engine_Engine.PartIndex(part), health)
    Trace("External_Heal", NameOf(caster) + " -> " + NameOf(target) + " part:" + part + " health:" + health + " points:" + healed)
    if narrate && text != ""
        DirectNarrate(text, caster, target, "heal")
    endif
    main.StartSync()
    return healed
EndFunction

; Torture points per part of target (Injury_Engine_Engine.PartPointsJson); "" when not ready.
String Function External_PartPoints(Actor target) global
    if Get() == None || target == None
        return ""
    endif
    return Injury_Engine_Engine.PartPointsJson(target)
EndFunction

Bool Function External_SexualParts() global
    Injury_Engine_Main main = Get()
    return main != None && main.include_sexual_parts
EndFunction

; Writes injury_engine.body.include_sexual_parts and applies it now.
Function External_SetSexualParts(Bool enabled) global
    Injury_Engine_Main main = Get()
    if main == None
        return
    endif
    ; The patch JSON comes from C++: Papyrus literals keep \" verbatim and "true" can intern as "TRUE".
    String patch = Injury_Engine_Engine.ConfigPatchBool("injury_engine.body.include_sexual_parts", enabled)
    Bool ok = SkyrimNetApi.PatchConfig(main.PLUGIN_CONFIG, patch)
    main.include_sexual_parts = enabled
    Injury_Engine_Engine.SetIncludeSexualParts(enabled)
    Trace("External_SetSexualParts", "enabled:" + enabled + " patched:" + ok + " patch:" + patch)
EndFunction

; External_Damage for a torture type: count hits on part, then NarrateHits with cause (narrate) or nothing.
Int Function Damage(Actor attacker, Actor victim, String cause, String source, Int count, String part, Bool narrate)
    int index = Injury_Engine_Engine.PartIndex(part)
    int mask = 0
    int worst = 0
    int code = -1
    int hits = 0
    int i = 0
    while i < count
        code = Injury_Engine_Engine.HitPart(victim, attacker, source, index)
        if code >= 0
            hits += 1
            mask = Math.LogicalOr(mask, MaskOf(code))
            if LevelOf(code) > worst
                worst = LevelOf(code)
            endif
        endif
        i += 1
    endwhile
    Trace("Damage", NameOf(attacker) + " -> " + NameOf(victim) + " " + source + " part:" + part + " count:" + count + " parts:" + PartsText(victim, mask)         + " level:" + worst + " narrate:" + narrate + " cause:" + cause)
    if hits == 0
        return code
    endif
    if narrate
        NarrateHits(attacker, victim, source, mask, worst, hits, cause)
    else
        NotifyTorture(attacker, victim, source, hits, cause)
    endif
    ClearHealBatch(victim)
    StartSync()
    return code
EndFunction

; External_TortureText: the hits of Damage, no narration; returns Injury_Engine_Engine.HitText of them ("" when none landed).
String Function TortureText(Actor attacker, Actor victim, String source, String part, Int count)
    int index = Injury_Engine_Engine.PartIndex(part)
    if count < 1
        count = 1
    endif
    int mask = 0
    int worst = 0
    int hits = 0
    int code = -1
    int i = 0
    while i < count
        code = Injury_Engine_Engine.HitPart(victim, attacker, source, index)
        if code >= 0
            hits += 1
            mask = Math.LogicalOr(mask, MaskOf(code))
            if LevelOf(code) > worst
                worst = LevelOf(code)
            endif
        endif
        i += 1
    endwhile
    Trace("TortureText", NameOf(attacker) + " -> " + NameOf(victim) + " " + source + " part:" + part + " count:" + count + " hits:" + hits + " parts:" + PartsText(victim, mask) + " level:" + worst)
    if hits == 0
        return ""
    endif
    NotifyTorture(attacker, victim, source, hits, "")
    ClearHealBatch(victim)
    StartSync()
    return Injury_Engine_Engine.HitText(source, attacker, victim, mask, worst, hits)
EndFunction

Int Function Strike(Actor attacker, Actor victim, String text, Int count, String part, Bool narrate, String source)
    int index = Injury_Engine_Engine.PartIndex(part)
    if count < 1
        count = 1
    endif
    int mask = 0
    int worst = 0
    int hits = 0
    int code = -1
    int i = 0
    while i < count
        code = Injury_Engine_Engine.HitPart(victim, attacker, source, index)
        if code >= 0
            hits += 1
            mask = Math.LogicalOr(mask, MaskOf(code))
            if LevelOf(code) > worst
                worst = LevelOf(code)
            endif
        endif
        i += 1
    endwhile
    Trace("Strike", NameOf(attacker) + " -> " + NameOf(victim) + " " + source + " part:" + part + " count:" + count + " parts:" + PartsText(victim, mask) + " level:" + worst)
    if hits == 0
        if narrate && text != ""
            DirectNarrate(text, attacker, victim, "torture") ; nothing landed: the caller's own line only
        endif
        return code
    endif
    if narrate
        ; the same path as External_Damage: the scene and the reply gate, the caller's text leading the line, so an
        ; open scene for this pair does not speak beside it
        NarrateHits(attacker, victim, source, mask, worst, hits, text)
    else
        NotifyTorture(attacker, victim, source, hits, text)
    endif
    ClearHealBatch(victim)
    StartSync()
    return code
EndFunction
