Scriptname Injury_Engine_Actions extends Quest

; LLM actions (torture begins / stops, Stop_Fighting, Stop_Fighting_by_Yielding, Start_Fighting). They are SkyrimNet YAML
; actions (SKSE/Plugins/SkyrimNet/external/goodprovider.injuryengine/actions/<name>.yaml): eligibility is in the YAML,
; and each one calls the member function of the same role below with its positional parameters (speaker first).
; Torture texts: SKSE/Plugins/Injury_Engine/injuries/<type>.json (no_whip, summary).

Injury_Engine_Main Property main Auto

; A truce accepted by the target calms every NPC involved (Aggression 0) for this many game hours
Float Property TRUCE_HOURS = 24.0 AutoReadOnly
; StorageUtil: original Aggression and the expiry game time (days) per calmed actor; the calmed actors, on this quest
String Property KEY_TRUCE_AGGRESSION = "injury_engine.truce_aggression" AutoReadOnly
String Property KEY_TRUCE_UNTIL = "injury_engine.truce_until" AutoReadOnly
String Property KEY_TRUCE_LIST = "injury_engine.truce_actors" AutoReadOnly
; StorageUtil: the truce partner per calmed actor, as saved before 0.1.2 (one partner); migrated to the lists below
String Property KEY_TRUCE_WITH = "injury_engine.truce_with" AutoReadOnly
; StorageUtil: every truce partner of a calmed actor and that truce's end (game days), parallel lists on the actor.
; The DLL's pair-keyed truce guard is noted again from them on load.
String Property KEY_TRUCE_PARTNERS = "injury_engine.truce_partners" AutoReadOnly
String Property KEY_TRUCE_PARTNER_UNTIL = "injury_engine.truce_partner_until" AutoReadOnly
; TakeTruces / TruceSpeakers / ... share one C++ buffer: only one drain at a time. An answer whose event arrives while
; another thread drains sets truces_again, and the drainer goes round once more, so no answer waits for the next one.
Bool Property truces_draining = False Auto Hidden
Bool Property truces_again = False Auto Hidden

; Torture_Target (retired, older saves): real time an action started on its speaker (one action per speaker at a time; older than
; ACTION_MAX, or in the future (a new game process), it is left over from an action a load cut short)
String Property KEY_ACTION_START = "injury_engine.action_start" AutoReadOnly
Float Property ACTION_MAX = 60.0 AutoReadOnly
; A torture lent the speaker a padded whip (int 1) and the weapon it held before (form); the lent-to actors are
; listed on this quest so a whip an action left behind (a load cut it short) is taken back on the next load
String Property KEY_WHIP_LENT = "injury_engine.whip_lent" AutoReadOnly
String Property KEY_WHIP_PREVIOUS = "injury_engine.whip_previous" AutoReadOnly
String Property KEY_WHIP_LENT_LIST = "injury_engine.whip_lent_actors" AutoReadOnly

Function Trace(String func, String msg, Bool notification=False) global
    Debug.Trace("[Injury_Engine_Actions] " + func + ": " + msg)
    if notification
        Debug.Notification(msg)
    endif
EndFunction

Function Setup()
    truces_draining = False
    truces_again = False
    Injury_Engine_Torture tortures = Injury_Engine_Torture.Get()
    if tortures != None
        tortures.Validate() ; before ReturnLentWhips: a torture that can't go on gives its whip back itself
    endif
    ReturnLentWhips()
    UnRegisterForModEvent("Injury_Engine_Truce")
    RegisterForModEvent("Injury_Engine_Truce", "OnTruce")
    RestoreExpiredTruces(True) ; a truce that ran out while the game was not running; the guard for the others
EndFunction

Injury_Engine_Actions Function GetActions() global
    return Game.GetFormFromFile(0x800, "Injury_Engine.esp") as Injury_Engine_Actions
EndFunction

; Action type -> injury source id ("" for an unknown type). Aliases live on each torture file as action.alias.
String Function SourceOfType(String type) global
    return Injury_Engine_Engine.SourceOfAlias(type)
EndFunction

; Torture_Target (retired 2026-11-28; kept for an old YAML override): a short torture, now the same as
; SpeakerTorturesTarget with hits "few" (strikeCount is ignored; the setting few_strikes counts the strikes).
Function TortureTarget(Actor speaker, Actor target, String type, String strikeCount)
    if main != None
        BeginTorture(speaker, speaker, target, type, False, main.few_strikes)
    endif
EndFunction

; True while a Torture_Target action runs on speaker (started less than ACTION_MAX real seconds ago). Nothing sets it
; any more (Torture_Target runs as a torture slot); kept for a save made during an old action.
Bool Function ActionRunning(Actor speaker)
    if !StorageUtil.HasFloatValue(speaker, KEY_ACTION_START)
        return False
    endif
    Float age = Utility.GetCurrentRealTime() - StorageUtil.GetFloatValue(speaker, KEY_ACTION_START)
    return age >= 0.0 && age < ACTION_MAX
EndFunction

; Takes back the weapon a torture lent the speaker (padded whip or DOMSlap) and re-equips previous (None: nothing).
Function ReturnWhip(Actor speaker, Weapon whip, Weapon previous)
    if whip != None
        speaker.UnequipItem(whip, false, true)
        if speaker.GetItemCount(whip) > 0
            speaker.RemoveItem(whip, 1, true)
        endif
    endif
    if previous != None && previous != whip && speaker.GetItemCount(previous) > 0
        speaker.EquipItem(previous, false, true)
    endif
    StorageUtil.UnsetIntValue(speaker, KEY_WHIP_LENT)
    StorageUtil.UnsetFormValue(speaker, KEY_WHIP_PREVIOUS)
    StorageUtil.UnsetFormValue(speaker, KEY_LENT_WEAPON)
    StorageUtil.FormListRemove(self, KEY_WHIP_LENT_LIST, speaker, true)
EndFunction

; From Setup (every load): an actor armed (ArmTorture) or lent a weapon by an action or torture that is no longer
; running (a load cut it short) gets its hands back.
Function ReturnLentWhips()
    int i = StorageUtil.FormListCount(self, KEY_HELD_LIST) - 1
    while i >= 0
        Actor held = StorageUtil.FormListGet(self, KEY_HELD_LIST, i) as Actor
        if held == None
            StorageUtil.FormListRemoveAt(self, KEY_HELD_LIST, i)
        else
            ReleaseVictim(held) ; keeps a victim a running torture slot holds (Torture.Validate ran first)
        endif
        i -= 1
    endwhile
    i = StorageUtil.FormListCount(self, KEY_ARMED_LIST) - 1
    while i >= 0
        Actor a = StorageUtil.FormListGet(self, KEY_ARMED_LIST, i) as Actor
        if a == None
            StorageUtil.FormListRemoveAt(self, KEY_ARMED_LIST, i)
        elseif !ActionRunning(a) && !TortureBusy(a)
            Trace("ReturnLentWhips", "re-equipping " + a.GetDisplayName() + " after a cut-short torture")
            DisarmTorture(a)
            ClearActionFlags(a)
        endif
        i -= 1
    endwhile
    i = StorageUtil.FormListCount(self, KEY_WHIP_LENT_LIST) - 1
    while i >= 0
        Actor a = StorageUtil.FormListGet(self, KEY_WHIP_LENT_LIST, i) as Actor
        if a == None
            StorageUtil.FormListRemoveAt(self, KEY_WHIP_LENT_LIST, i)
        elseif !ActionRunning(a) && !TortureBusy(a)
            Trace("ReturnLentWhips", "taking back the weapon lent to " + a.GetDisplayName())
            ReturnWhip(a, LentWeapon(a), StorageUtil.GetFormValue(a, KEY_WHIP_PREVIOUS) as Weapon)
            ClearActionFlags(a)
        endif
        i -= 1
    endwhile
EndFunction

Function ClearActionFlags(Actor a)
    StorageUtil.UnsetFloatValue(a, KEY_ACTION_START)
    if main != None
        StorageUtil.UnsetIntValue(a, main.KEY_IN_ACTION)
        StorageUtil.UnsetFloatValue(a, main.KEY_IN_ACTION_TIME)
    endif
EndFunction

;----------------------------------------------------------------------------------------------------
; Running tortures (until stopped): YAML categories TortureBegins (SpeakerTorturesTarget, TargetTorturesSpeaker) and
; TortureStops (SpeakerStopsTorturingTarget, TargetStopsTorturingSpeaker), and the SkyrimNet_SexLab TargetMenu torture
; panel (TM_StartTorture / TM_StopTorture, status query TortureStatus). The slots are Injury_Engine_Torture
; (Injury_Engine_TortureSlot); while one runs, the torturer is in Injury_Engine_TorturerFaction and the victim in
; Injury_Engine_TorturedFaction (the YAML gates). Methods: whip|slap|punch (slap with Diary of Mine), plus
; fire|frost|shock when the torturer knows the "Torture" spell or its vanilla Flames / Frostbite / Sparks (then the
; torture spell is added). The whip needs the padded whip while require_whip is on (one is lent otherwise).
; Methods without an attack animation (pinch, pull) are never offered or started.
;----------------------------------------------------------------------------------------------------

; Methods offered by the actions and the panel: only those a real attack animation carries. pinching and pulling stay
; injury sources (External_Torture, SkyrimNet_SexLab) but are never offered here.
String Property BASE_METHODS = "whip,slap,punch" AutoReadOnly
String Property ALL_METHODS = "whip,slap,punch,fire,frost,shock" AutoReadOnly
; Diary of Mine's slap weapon (DOMSlap); slapping.json classifies its hits as slapping torture
Int Property FORM_DOM_SLAP = 0x404724 AutoReadOnly
; Diary of Mine factions: DOMPlayerSlaveFaction (a slave, DOM_API.IsDOMSlave) and DOMShouldHoldWeapons (the slave may
; hold weapons). DOM_Actor.OnObjectEquipped takes back any weapon equipped on a slave without that permission.
Int Property FORM_DOM_SLAVE_FACTION = 0x56C505 AutoReadOnly
Int Property FORM_DOM_HOLD_WEAPONS = 0x88C6D9 AutoReadOnly
; StorageUtil on an armed torturer: what it held before ArmTorture (right / left weapon, right / left spell) and the
; source it was armed for; the armed actors are listed on this quest so a load that cut an action short re-equips them
String Property KEY_ARM_RIGHT = "injury_engine.arm_right" AutoReadOnly
String Property KEY_ARM_LEFT = "injury_engine.arm_left" AutoReadOnly
String Property KEY_ARM_SPELL_RIGHT = "injury_engine.arm_spell_right" AutoReadOnly
String Property KEY_ARM_SPELL_LEFT = "injury_engine.arm_spell_left" AutoReadOnly
String Property KEY_ARM_SOURCE = "injury_engine.arm_source" AutoReadOnly
String Property KEY_ARMED_LIST = "injury_engine.armed_actors" AutoReadOnly
; StorageUtil: the weapon a lend gave (padded whip or DOMSlap); unset = the padded whip (older saves)
String Property KEY_LENT_WEAPON = "injury_engine.lent_weapon" AutoReadOnly

; True while a has a running torture, as torturer or as victim.
Bool Function TortureBusy(Actor a)
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    return t != None && a != None && (t.IsTorturing(a) || t.IsTortured(a))
EndFunction

; The "Torture" spell a spell source casts (None for every other source).
Spell Function TortureSpellFor(String source)
    if main == None
        return None
    elseif source == "fire"
        return main.TortureFlames
    elseif source == "frost"
        return main.TortureFrostbite
    elseif source == "shock"
        return main.TortureSparks
    endif
    return None
EndFunction

; The vanilla spell whose knowledge also allows a spell source: Flames, Frostbite, Sparks (Skyrim.esm).
Spell Function VanillaSpellFor(String source)
    if source == "fire"
        return Game.GetFormFromFile(0x012FCD, "Skyrim.esm") as Spell
    elseif source == "frost"
        return Game.GetFormFromFile(0x02B96B, "Skyrim.esm") as Spell
    elseif source == "shock"
        return Game.GetFormFromFile(0x02DD2A, "Skyrim.esm") as Spell
    endif
    return None
EndFunction

; Diary of Mine's slap weapon, None without Diary of Mine.
Weapon Function SlapWeapon()
    if Game.GetModByName("DiaryOfMine.esm") == 255
        return None
    endif
    return Game.GetFormFromFile(FORM_DOM_SLAP, "DiaryOfMine.esm") as Weapon
EndFunction

; True for a Diary of Mine slave without DOM's weapon permission: DOM unequips every weapon we equip on it (whip, DOMSlap),
; so the strikes would fight DOM's equipment script (2026-11-28). Such an actor punches or casts instead.
Bool Function WeaponsForbidden(Actor a)
    if a == None || Game.GetModByName("DiaryOfMine.esm") == 255
        return False
    endif
    Faction slave = Game.GetFormFromFile(FORM_DOM_SLAVE_FACTION, "DiaryOfMine.esm") as Faction
    if slave == None || !a.IsInFaction(slave)
        return False
    endif
    Faction hold = Game.GetFormFromFile(FORM_DOM_HOLD_WEAPONS, "DiaryOfMine.esm") as Faction
    return hold == None || !a.IsInFaction(hold)
EndFunction

; Diary of Mine weapon permission of a, for the panel's Allow / Disallow button: "allowed" (a DOM slave that may hold
; weapons), "forbidden" (a DOM slave that may not, WeaponsForbidden), "" (no DOM, not a DOM slave).
String Function DomWeapons(Actor a)
    if a == None || Game.GetModByName("DiaryOfMine.esm") == 255
        return ""
    endif
    Faction slave = Game.GetFormFromFile(FORM_DOM_SLAVE_FACTION, "DiaryOfMine.esm") as Faction
    if slave == None || !a.IsInFaction(slave)
        return ""
    elseif WeaponsForbidden(a)
        return "forbidden"
    endif
    return "allowed"
EndFunction

Bool Function IsSlap(String source)
    return source != "" && source == SourceOfType("slap")
EndFunction

Bool Function IsPunch(String source)
    return source != "" && source == SourceOfType("punch")
EndFunction

; True for a source an attack animation carries: whip, slap (DOMSlap), punch, the three spells.
Bool Function IsAnimated(String source)
    if main == None || source == ""
        return False
    endif
    return source == main.SOURCE_WHIP || IsSlap(source) || IsPunch(source) || TortureSpellFor(source) != None
EndFunction

; Can a torture with source: a spell source needs its torture spell or the vanilla one, slap needs Diary of Mine,
; a source without an attack animation never.
Bool Function CanUseSource(Actor a, String source)
    if !IsAnimated(source)
        return False
    elseif IsSlap(source)
        return SlapWeapon() != None && !WeaponsForbidden(a)
    endif
    Spell torture = TortureSpellFor(source)
    if torture == None
        return True
    endif
    Spell vanilla = VanillaSpellFor(source)
    return a != None && (a.HasSpell(torture) || (vanilla != None && a.HasSpell(vanilla)))
EndFunction

; Methods a can torture with, comma separated (panel pulldown).
; Every method is listed; one a can't use now is "!<method>:<reason>" (the panel greys it out and names the reason):
; "!whip:slave" / "!slap:slave" for a Diary of Mine slave without weapon permission (WeaponsForbidden), "!whip:whip"
; while require_whip is on and a carries no padded whip (and none is lent), "!slap:dom" without Diary of Mine,
; "!fire:spell" / "!frost:spell" / "!shock:spell" without the spell.
String Function MethodsFor(Actor a)
    String methods = "whip"
    if !CanWhip(a)
        if WeaponsForbidden(a)
            methods = "!whip:slave"
        else
            methods = "!whip:whip"
        endif
    endif
    methods += "," + MethodFlag(a, "slap")
    methods += ",punch"
    methods += "," + MethodFlag(a, "fire")
    methods += "," + MethodFlag(a, "frost")
    methods += "," + MethodFlag(a, "shock")
    return methods
EndFunction

String Function MethodFlag(Actor a, String method)
    String source = SourceOfType(method)
    if source != "" && CanUseSource(a, source)
        return method
    elseif method == "slap"
        if SlapWeapon() == None
            return "!slap:dom"
        endif
        return "!slap:slave"
    endif
    return "!" + method + ":spell"
EndFunction

; Can a whip now: require_whip off (a whip is lent), a carries the padded whip, or one is already lent to it.
Bool Function CanWhip(Actor a)
    if main == None || a == None || WeaponsForbidden(a)
        return False
    endif
    return !main.require_whip || a.GetItemCount(main.PaddedWhip) > 0 || LentWeapon(a) == main.PaddedWhip
EndFunction

; Can a torture with source now (spells known, whip carried or lendable, slap with Diary of Mine, punch always).
Bool Function SourceAvailable(Actor a, String source)
    if main != None && source == main.SOURCE_WHIP
        return CanWhip(a)
    endif
    return CanUseSource(a, source)
EndFunction

; The first source a can use now, in method order (punch at the latest).
String Function FirstAvailableSource(Actor a)
    String[] methods = StringUtil.Split(ALL_METHODS, ",")
    int i = 0
    while i < methods.Length
        String s = SourceOfType(methods[i])
        if s != "" && Injury_Engine_Engine.IsTorture(s) && SourceAvailable(a, s)
            return s
        endif
        i += 1
    endwhile
    return SourceOfType("punch")
EndFunction

; How close (units, GetDistance between centers) a strike with source connects. Measured 2026-11-28: whip, slap and
; punch hits landed up to ~1.2 m and missed beyond; the strike chain pauses above this and glides the torturer in to
; ~1 m (StrikeChain kStepMax). The whip gets more: each whip swing moved the torturer back 0.3-0.6 m, and the lash lands
; on the swing's HitFrame anyway, so the torturer stands still until the victim is almost out of the whip's reach.
Float Function StrikeReach(String source)
    if TortureSpellFor(source) != None
        return 250.0
    endif
    if main != None && source == main.SOURCE_WHIP
        return 95.0
    endif
    return 80.0 ; slap, punch
EndFunction

; Where a walk aims: this far from the victim (units), well inside StrikeReach.
Float Function StandOff(Float reach)
    return reach * 0.56
EndFunction

; Makes a walk straight up to victim and stand StandOff(reach) from it on its own side, facing it. The point lies on the
; line from the victim toward a (not in front of the victim: from behind, that made a circle around it, 2026-11-28);
; call again every poll so the line follows both actors. Returns at once (KeepOffsetFromActor is a movement override,
; not latent): never use the latent PathToReference here, on a follower with its override lifted it can never return
; and blocks the caller (2026-11-28). Not saved: re-apply after a load. StopApproach ends it.
Function Approach(Actor a, Actor victim, Float reach)
    if a == None || victim == None
        return
    endif
    Float rel = victim.GetHeadingAngle(a) ; degrees, a's direction relative to the victim's facing
    Float offset = StandOff(reach)
    a.KeepOffsetFromActor(victim, Math.sin(rel) * offset, Math.cos(rel) * offset, 0.0, 0.0, 0.0, rel + 180.0, reach * 3.0, 15.0)
EndFunction

Function StopApproach(Actor a)
    if a != None
        a.ClearKeepOffsetFromActor()
    endif
EndFunction

; Stuck walks (2026-11-28, Nia stood 3.7 m from Coralyn for 14 s): like SexLab / OStim, a walk that makes no progress
; ends in a teleport. Progress = STUCK_PROGRESS units closer within STUCK_SECONDS; a walk longer than APPROACH_MAX, a
; start farther than TELEPORT_FAR, or the victim in another cell teleports too.
Float Property STUCK_SECONDS = 3.0 AutoReadOnly
Float Property STUCK_PROGRESS = 20.0 AutoReadOnly
Float Property APPROACH_MAX = 10.0 AutoReadOnly
Float Property TELEPORT_FAR = 1400.0 AutoReadOnly ; 20 m

; True when a walk to victim should not even start: too far, or not in the same cell.
Bool Function TooFarToWalk(Actor a, Actor victim)
    return a.GetParentCell() != victim.GetParentCell() || a.GetDistance(victim) > TELEPORT_FAR
EndFunction

; Puts a StandOff(reach) from victim on a's own side of it, facing it. Never the player. MoveTo lands on the ground
; near the spot, so no navmesh test is needed.
Function TeleportNear(Actor a, Actor victim, Float reach, String why)
    if a == None || victim == None || a == Game.GetPlayer()
        return
    endif
    StopApproach(a)
    Float from = a.GetDistance(victim)
    Float angle = victim.GetAngleZ() + victim.GetHeadingAngle(a) ; world direction from the victim toward a
    Float offset = StandOff(reach)
    a.MoveTo(victim, Math.sin(angle) * offset, Math.cos(angle) * offset, 0.0, false)
    a.SetAngle(0.0, 0.0, a.GetAngleZ() + a.GetHeadingAngle(victim))
    Float meters = 70.0
    if main != None
        meters = main.UNITS_PER_METER
    endif
    Trace("TeleportNear", a.GetDisplayName() + " teleported to " + victim.GetDisplayName() + " (" + why + ", " + (from / meters) + "m)")
EndFunction

;----------------------------------------------------------------------------------------------------
; The victim (the torture slots): an NPC victim holds still (package override 0x828) and cowers
; (Skyrim.esm IDLE IdleCoweringLoose 0x0EFC68, anim event IdleCowering, a loop) for the first half of the way to the
; collapse (Engine.TortureProgress below COVER_PROGRESS), then, with Diary of Mine installed, covers itself (DOM's
; default covering pose, anim event DOMZaZCoverSelfF / DOMZaZCoverSelfM) until the torture ends; while it is downed
; (torture bleedout) nothing is sent, and a hit stagger, a package idle or getting up breaks the loop, so KeepCowering
; sends the pose again every COWER_REFRESH (at once when the pose changes). The player keeps control: no package, no
; forced idle.
;----------------------------------------------------------------------------------------------------

String Property KEY_COWER_TIME = "injury_engine.cower_time" AutoReadOnly ; StorageUtil float on the victim: last cower
String Property KEY_HELD_LIST = "injury_engine.held_victims" AutoReadOnly ; form list on this quest: held victims
String Property KEY_COWER_POSE = "injury_engine.cower_pose" AutoReadOnly ; StorageUtil int on the victim: 1 cower, 2 cover
Float Property COWER_REFRESH = 3.0 AutoReadOnly
String Property COWER_EVENT = "IdleCowering" AutoReadOnly
Float Property COVER_PROGRESS = 0.5 AutoReadOnly ; TortureProgress from which the victim covers itself instead of cowering
String Property COVER_EVENT_FEMALE = "DOMZaZCoverSelfF" AutoReadOnly ; Diary of Mine's default covering poses
String Property COVER_EVENT_MALE = "DOMZaZCoverSelfM" AutoReadOnly

; True while a is in a SexLab or OStim scene (the same factions the DLL's torture bleedout checks).
Bool Function InSexScene(Actor a)
    if Game.GetModByName("SexLab.esm") != 255
        Faction f = Game.GetFormFromFile(0x00E50F, "SexLab.esm") as Faction
        if f != None && a.IsInFaction(f)
            return True
        endif
    endif
    if Game.GetModByName("OStim.esp") != 255
        Faction o = Game.GetFormFromFile(0x000ECA, "OStim.esp") as Faction
        if o != None && a.IsInFaction(o)
            return True
        endif
    endif
    return False
EndFunction

Function HoldVictim(Actor victim)
    if victim == None || victim == Game.GetPlayer() || victim.IsDead()
        return
    endif
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if t != None
        ActorUtil.AddPackageOverride(victim, t.StillPackage(), 100, 1)
        victim.EvaluatePackage()
    endif
    StorageUtil.FormListAdd(self, KEY_HELD_LIST, victim, false)
    Cower(victim)
EndFunction

Function Cower(Actor victim)
    if victim == None || victim == Game.GetPlayer() || victim.IsDead() || Injury_Engine_Engine.IsDowned(victim) || !victim.Is3DLoaded() \
        || InSexScene(victim)
        return
    endif
    Int pose = VictimPose(victim)
    String anim = COWER_EVENT
    if pose == 2
        anim = COVER_EVENT_FEMALE
        if victim.GetLeveledActorBase().GetSex() != 1
            anim = COVER_EVENT_MALE
        endif
    endif
    if pose != StorageUtil.GetIntValue(victim, KEY_COWER_POSE, 0)
        Trace("Cower", victim.GetDisplayName() + " pose:" + anim + " progress:" + Injury_Engine_Engine.TortureProgress(victim))
    endif
    Debug.SendAnimationEvent(victim, anim)
    StorageUtil.SetIntValue(victim, KEY_COWER_POSE, pose)
    StorageUtil.SetFloatValue(victim, KEY_COWER_TIME, Utility.GetCurrentRealTime())
EndFunction

; The pose the victim should hold now: 1 cower (first half of the way to the collapse, or no Diary of Mine), 2 cover.
Int Function VictimPose(Actor victim)
    if Injury_Engine_Engine.TortureProgress(victim) >= COVER_PROGRESS && Game.GetModByName("DiaryOfMine.esm") != 255
        return 2
    endif
    return 1
EndFunction

; Sends the pose again when COWER_REFRESH has passed since the last one, or at once when the pose changes (from the
; slot tick).
Function KeepCowering(Actor victim)
    if victim == None || victim == Game.GetPlayer()
        return
    endif
    Float now = Utility.GetCurrentRealTime()
    Float last = StorageUtil.GetFloatValue(victim, KEY_COWER_TIME, 0.0)
    if last <= 0.0 || now < last || now - last >= COWER_REFRESH || VictimPose(victim) != StorageUtil.GetIntValue(victim, KEY_COWER_POSE, 0)
        Cower(victim)
    endif
EndFunction

; Ends the hold, unless another running torture still holds the victim: the package goes, and a victim that is not
; downed stands up.
Function ReleaseVictim(Actor victim)
    if victim == None
        return
    endif
    StorageUtil.FormListRemove(self, KEY_HELD_LIST, victim, true)
    StorageUtil.UnsetFloatValue(victim, KEY_COWER_TIME)
    StorageUtil.UnsetIntValue(victim, KEY_COWER_POSE)
    if victim == Game.GetPlayer()
        return
    endif
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if t != None
        if t.IsTortured(victim)
            return
        endif
        ActorUtil.RemovePackageOverride(victim, t.StillPackage())
    endif
    if !victim.IsDead() && !Injury_Engine_Engine.IsDowned(victim) && !InSexScene(victim)
        Debug.SendAnimationEvent(victim, "IdleForceDefaultState")
    endif
    victim.EvaluatePackage()
EndFunction

;----------------------------------------------------------------------------------------------------
; Arming and striking (the torture slots). Every strike is a real attack animation:
; whip: swing + Main.Lash (the swing's own ENCH hit is ignored through in_action); slap (DOMSlap) and punch: the swing's
; real hit, which the DLL classifies as slapping / punching torture (no scripted hit, it would count twice); fire /
; frost / shock: the equipped "Torture" spell cast with the cast animation, whose ticks the DLL turns into torture.
;----------------------------------------------------------------------------------------------------

; The weapon a lend gave a (None when nothing is lent).
Weapon Function LentWeapon(Actor a)
    if a == None || StorageUtil.GetIntValue(a, KEY_WHIP_LENT) != 1
        return None
    endif
    Weapon w = StorageUtil.GetFormValue(a, KEY_LENT_WEAPON) as Weapon
    if w == None && main != None
        w = main.PaddedWhip
    endif
    return w
EndFunction

; Remembers a's hands, then equips what source needs and draws. False when it can't (whip with require_whip on and
; none carried: an action.no_whip event says so; slap without Diary of Mine). The whip and DOMSlap are lent when a
; carries none.
Bool Function ArmTorture(Actor a, Actor victim, String source)
    if main == None || a == None
        return False
    endif
    Weapon whip = main.PaddedWhip
    Weapon tool = None
    if source == main.SOURCE_WHIP
        tool = whip
    elseif IsSlap(source)
        tool = SlapWeapon()
        if tool == None
            Trace("ArmTorture", "slap needs Diary of Mine")
            return False
        endif
    endif
    if tool != None && WeaponsForbidden(a) ; DOM would take it back at once: an endless equip loop
        Trace("ArmTorture", a.GetDisplayName() + " may not hold weapons (Diary of Mine), " + source + " refused")
        return False
    endif
    if tool == whip && a.GetItemCount(whip) < 1 && LentWeapon(a) != whip && main.require_whip
        String noWhip = Injury_Engine_Engine.ActionText(main.SOURCE_WHIP, "action.no_whip", a, victim, 0)
        Injury_Engine_Main.ShortEvent(noWhip, a, victim, "torture", "whip_lash_no_whip_" + a.GetFormID(), "whip_lash", (main.event_ttl * 1000.0) as int)
        Trace("ArmTorture", a.GetDisplayName() + " has no padded whip")
        return False
    endif

    if StorageUtil.FormListFind(self, KEY_ARMED_LIST, a) < 0 ; a re-arm (restart, load) keeps the first saved hands
        StorageUtil.SetFormValue(a, KEY_ARM_RIGHT, a.GetEquippedWeapon(false))
        StorageUtil.SetFormValue(a, KEY_ARM_LEFT, a.GetEquippedWeapon(true))
        StorageUtil.SetFormValue(a, KEY_ARM_SPELL_RIGHT, a.GetEquippedSpell(1))
        StorageUtil.SetFormValue(a, KEY_ARM_SPELL_LEFT, a.GetEquippedSpell(0))
        StorageUtil.FormListAdd(self, KEY_ARMED_LIST, a, false)
    endif
    StorageUtil.SetStringValue(a, KEY_ARM_SOURCE, source)

    Weapon lent = LentWeapon(a)
    if lent != None && lent != tool ; a lend of the other tool goes back first
        ReturnWhip(a, lent, None)
    endif
    if tool != None && a.GetItemCount(tool) < 1
        StorageUtil.SetIntValue(a, KEY_WHIP_LENT, 1)
        StorageUtil.SetFormValue(a, KEY_WHIP_PREVIOUS, StorageUtil.GetFormValue(a, KEY_ARM_RIGHT))
        StorageUtil.SetFormValue(a, KEY_LENT_WEAPON, tool)
        StorageUtil.FormListAdd(self, KEY_WHIP_LENT_LIST, a, false)
        a.AddItem(tool, 1, true)
        Trace("ArmTorture", a.GetDisplayName() + " is lent " + tool.GetName())
    endif
    Spell cast = TortureSpellFor(source)
    if cast != None && !a.HasSpell(cast)
        a.AddSpell(cast, false)
        Trace("ArmTorture", a.GetDisplayName() + " learns " + cast.GetName())
    endif
    EnsureArmed(a, source)
    a.DrawWeapon() ; at once: the torture slot keeps the hold package (WeaponDrawn) on during the walk, so it stays out
    return True
EndFunction

; Puts the hands the way source needs them (NPCs re-equip their own weapons on their own, so every strike checks).
Function EnsureArmed(Actor a, String source)
    Weapon tool = None
    if source == main.SOURCE_WHIP
        tool = main.PaddedWhip
    elseif IsSlap(source)
        tool = SlapWeapon()
    endif
    Spell cast = TortureSpellFor(source)
    if tool != None
        UnequipSpells(a)
        if a.GetEquippedWeapon(false) != tool
            a.EquipItem(tool, false, true)
        endif
        Weapon left = a.GetEquippedWeapon(true)
        if left != None && left != tool
            a.UnequipItem(left, false, true)
        endif
    elseif cast != None
        UnequipWeapons(a)
        if a.GetEquippedSpell(1) != cast
            a.EquipSpell(cast, 1)
        endif
        Spell leftSpell = a.GetEquippedSpell(0)
        if leftSpell != None && leftSpell != cast
            a.UnequipSpell(leftSpell, 0)
        endif
    else ; punch: empty hands, or the DLL can't tell the fist from a weapon in the other hand
        UnequipWeapons(a)
        UnequipSpells(a)
    endif
EndFunction

Function UnequipWeapons(Actor a)
    Weapon w = a.GetEquippedWeapon(false)
    if w != None
        a.UnequipItem(w, false, true)
    endif
    w = a.GetEquippedWeapon(true)
    if w != None
        a.UnequipItem(w, false, true)
    endif
EndFunction

Function UnequipSpells(Actor a)
    Spell s = a.GetEquippedSpell(1)
    if s != None
        a.UnequipSpell(s, 1)
    endif
    s = a.GetEquippedSpell(0)
    if s != None
        a.UnequipSpell(s, 0)
    endif
EndFunction

; Undoes ArmTorture: sheathes, takes back a lent whip / DOMSlap, drops the torture spell from the hand and re-equips
; what a held before. Nothing when a was not armed.
Function DisarmTorture(Actor a)
    if a == None
        return
    elseif StorageUtil.FormListFind(self, KEY_ARMED_LIST, a) < 0
        if LentWeapon(a) != None ; armed by an older version: only the lend is known
            a.SheatheWeapon()
            ReturnWhip(a, LentWeapon(a), StorageUtil.GetFormValue(a, KEY_WHIP_PREVIOUS) as Weapon)
        endif
        return
    endif
    String source = StorageUtil.GetStringValue(a, KEY_ARM_SOURCE)
    if !a.IsDead()
        a.SheatheWeapon()
    endif
    Weapon right = StorageUtil.GetFormValue(a, KEY_ARM_RIGHT) as Weapon
    Weapon left = StorageUtil.GetFormValue(a, KEY_ARM_LEFT) as Weapon
    Spell spellRight = StorageUtil.GetFormValue(a, KEY_ARM_SPELL_RIGHT) as Spell
    Spell spellLeft = StorageUtil.GetFormValue(a, KEY_ARM_SPELL_LEFT) as Spell
    Weapon lent = LentWeapon(a)
    if lent != None
        ReturnWhip(a, lent, None)
    endif
    Weapon held = a.GetEquippedWeapon(false)
    if held != None && held != right && (held == main.PaddedWhip || held == SlapWeapon())
        a.UnequipItem(held, false, true)
    endif
    Spell cast = TortureSpellFor(source)
    if cast != None && a.GetEquippedSpell(1) == cast && spellRight != cast
        a.UnequipSpell(cast, 1)
    endif
    if right != None && a.GetItemCount(right) > 0 && a.GetEquippedWeapon(false) != right
        a.EquipItem(right, false, true)
    endif
    if left != None && left != right && a.GetItemCount(left) > 0 && a.GetEquippedWeapon(true) != left
        a.EquipItem(left, false, true)
    endif
    if spellRight != None && a.HasSpell(spellRight) && a.GetEquippedSpell(1) != spellRight
        a.EquipSpell(spellRight, 1)
    endif
    if spellLeft != None && a.HasSpell(spellLeft) && a.GetEquippedSpell(0) != spellLeft
        a.EquipSpell(spellLeft, 0)
    endif
    StorageUtil.UnsetFormValue(a, KEY_ARM_RIGHT)
    StorageUtil.UnsetFormValue(a, KEY_ARM_LEFT)
    StorageUtil.UnsetFormValue(a, KEY_ARM_SPELL_RIGHT)
    StorageUtil.UnsetFormValue(a, KEY_ARM_SPELL_LEFT)
    StorageUtil.UnsetStringValue(a, KEY_ARM_SOURCE)
    StorageUtil.FormListRemove(self, KEY_ARMED_LIST, a, true)
EndFunction

; Injury source id -> method name (action.alias, else the id: "whipping" -> "whip", "fire" -> "fire").
String Function MethodOf(String source)
    if source == ""
        return ""
    endif
    String alias = Injury_Engine_Engine.Text(source, "action.alias")
    if alias != ""
        return alias
    endif
    return source
EndFunction

; Short-lived event when someone other than the two actors orders a torture or its end (the panel's initiator).
Function OrderEvent(Actor initiator, Actor torturer, Actor victim, String source, String textKey)
    if main == None || initiator == None || initiator == torturer || initiator == victim
        return
    endif
    String command = Injury_Engine_Engine.ActionText(source, textKey, torturer, victim, 0)
    if command == ""
        return
    endif
    Injury_Engine_Main.ShortEvent(Injury_Engine_Main.NameOf(initiator) + " orders " + command, initiator, torturer, "torture", \
        "torture_order_" + initiator.GetFormID() + "_" + torturer.GetFormID() + "_to_" + victim.GetFormID(), "torture_order", \
        (main.event_ttl * 1000.0) as int)
EndFunction

; Starts torturer's torture of victim with method. restart: a torturer that is already torturing switches to this
; torture (panel); without it (YAML) a begin is refused while either actor is in a torture. maxSwings > 0: a short
; torture (YAML hits "few") that ends after that many strikes; 0: until stopped. A downed victim is refused (a collapse
; ends a torture).
Bool Function BeginTorture(Actor initiator, Actor torturer, Actor victim, String method, Bool restart, Int maxSwings = 0)
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if main == None || t == None
        Trace("BeginTorture", "the torture quest is missing")
        return False
    endif
    if torturer == None || torturer == Game.GetPlayer() || torturer.IsDead() || torturer.IsInCombat()
        Trace("BeginTorture", "torturer can't torture now: " + torturer)
        return False
    endif
    if victim == None || victim == torturer || victim.IsDead()
        Trace("BeginTorture", "no valid victim: " + victim)
        return False
    endif
    if Injury_Engine_Engine.IsDowned(victim)
        Trace("BeginTorture", victim.GetDisplayName() + " is down")
        return False
    endif
    if t.IsTortured(torturer) || t.IsTorturing(victim) || ActionRunning(torturer)
        Trace("BeginTorture", "busy: " + torturer.GetDisplayName() + " / " + victim.GetDisplayName())
        return False
    endif
    if !restart && t.IsTorturing(torturer)
        Trace("BeginTorture", torturer.GetDisplayName() + " is already torturing, ignored")
        return False
    endif
    int victimSlot = t.SlotOfVictim(victim)
    if victimSlot >= 0 && t.Slot(victimSlot).GetActorReference() != torturer
        Trace("BeginTorture", victim.GetDisplayName() + " is already tortured by someone else")
        return False
    endif
    String source = SourceOfType(method)
    if source == "" || !Injury_Engine_Engine.IsTorture(source)
        source = FirstAvailableSource(torturer)
        Trace("BeginTorture", "unknown or unloaded method '" + method + "', using " + source)
    elseif !SourceAvailable(torturer, source)
        source = FirstAvailableSource(torturer)
        Trace("BeginTorture", torturer.GetDisplayName() + " can't use '" + method + "' now, using " + source)
    endif
    Trace("BeginTorture", Injury_Engine_Main.NameOf(initiator) + ": " + torturer.GetDisplayName() + " -> " + victim.GetDisplayName() + " " + source + " strikes:" + maxSwings)
    Bool switching = t.IsTorturing(torturer) ; a method switch: the scene's switch line covers it
    if !t.StartTorture(initiator, torturer, victim, source, maxSwings)
        return False
    endif
    OrderEvent(initiator, torturer, victim, source, "action.command")
    if !switching
        NarrateTorture("begin", torturer, victim, source, "")
    endif
    return True
EndFunction

; A running torture begins or ends (phase "begin" / "end"), worded by the source's action.begin / action.end.
; Settings "Torture begins" / "Torture ends": Direct Narration (in sight and the reply gate open; else a short-lived
; event, never held back), Event, Silent. A stop, the time limit and the end of a short torture ("done") use action.end,
; a collapse action.end_collapsed (no hit follows it, so the scene's session.json "collapse" line would never come);
; other end reasons (death, combat, unload, a method switch) say nothing: other lines cover them.
Function NarrateTorture(String phase, Actor torturer, Actor victim, String source, String reason)
    if main == None || torturer == None || victim == None || source == ""
        return
    endif
    int mode = main.torture_begin_mode
    String textKey = "action.begin"
    if phase == "end"
        mode = main.torture_end_mode
        textKey = "action.end"
        if reason == "collapsed"
            textKey = "action.end_collapsed"
        elseif reason != "time" && reason != "done" && StringUtil.Find(reason, "stopped") != 0
            return
        endif
    endif
    if mode == 2
        return
    endif
    String msg = Injury_Engine_Engine.ActionText(source, textKey, torturer, victim, 0)
    if msg == ""
        return
    endif
    Actor player = Game.GetPlayer()
    if mode == 0 && main.narration_enabled && main.PairVisible(torturer, victim) && main.ClaimNarration()
        if torturer == player || victim == player
            SkyrimNetApi.PurgeDialogue(true)
        endif
        Injury_Engine_Main.DirectNarrate(msg, torturer, victim, "torture", phase)
        return
    endif
    Injury_Engine_Main.ShortEvent(msg, torturer, victim, "torture", \
        "torture_" + phase + "_" + torturer.GetFormID() + "_to_" + victim.GetFormID(), "torture_" + phase, \
        (main.event_ttl * 1000.0) as int, phase)
EndFunction

; Ends torturer's torture (initiator for the order line). False when it was not torturing.
Bool Function EndTorture(Actor initiator, Actor torturer)
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if t == None
        return False
    endif
    int i = t.SlotOf(torturer)
    if i < 0
        Trace("EndTorture", Injury_Engine_Main.NameOf(torturer) + " is not torturing")
        return False
    endif
    Injury_Engine_TortureSlot s = t.Slot(i)
    Actor victim = s.victim
    String source = s.source
    s.Finish("stopped by " + Injury_Engine_Main.NameOf(initiator))
    OrderEvent(initiator, torturer, victim, source, "action.stop_command")
    return True
EndFunction

; YAML / panel hits -> strikes: a count ("3", "9") = a short torture that ends by itself after that many strikes (capped
; at MAX_HITS); "few" (legacy YAML value) = the setting few_strikes; "many", "12+" (panel), empty or anything else = 0
; (until stopped). A "+" means "or more", so "12+" is until stopped, not 12.
Int Property MAX_HITS = 50 AutoReadOnly

Int Function StrikesOfHits(String hits)
    if main != None && hits == "few"
        return main.few_strikes
    endif
    if hits == "" || StringUtil.Find(hits, "+") >= 0
        return 0
    endif
    int n = hits as int
    if n <= 0
        return 0
    endif
    if n > MAX_HITS
        return MAX_HITS
    endif
    return n
EndFunction

; SpeakerTorturesTarget.yaml (TortureBegins): the speaker tortures the target, a few strikes or until stopped.
Function SpeakerTorturesTarget(Actor speaker, Actor target, String type, String hits)
    BeginTorture(speaker, speaker, target, type, False, StrikesOfHits(hits))
EndFunction

; TargetTorturesSpeaker.yaml (TortureBegins): the target tortures the speaker (not the player), a few strikes or until
; stopped.
Function TargetTorturesSpeaker(Actor speaker, Actor target, String type, String hits)
    BeginTorture(speaker, target, speaker, type, False, StrikesOfHits(hits))
EndFunction

; SpeakerStopsTorturingTarget.yaml (TortureStops): the speaker stops its torture (target: a hint only).
Function SpeakerStopsTorturingTarget(Actor speaker, Actor target)
    EndTorture(speaker, speaker)
EndFunction

; TargetStopsTorturingSpeaker.yaml (TortureStops): whoever tortures the speaker stops (target: a hint only).
Function TargetStopsTorturingSpeaker(Actor speaker, Actor target)
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if t == None
        return
    endif
    int i = t.SlotOfVictim(speaker)
    if i < 0
        Trace("TargetStopsTorturingSpeaker", Injury_Engine_Main.NameOf(speaker) + " is not being tortured")
        return
    endif
    EndTorture(speaker, t.Slot(i).GetActorReference())
EndFunction

; SexLab TargetMenu torture panel (Start): method "stop" ends the torturer's torture. hits: the panel's hits pulldown
; ("3", "9", "many" for 12+; StrikesOfHits); empty (an older panel) = until stopped.
Function TM_StartTorture(Actor initiator, Actor torturer, Actor tortured, String method, String hits = "")
    if method == "stop"
        TM_StopTorture(initiator, torturer)
        return
    endif
    if !BeginTorture(initiator, torturer, tortured, method, True, StrikesOfHits(hits))
        if tortured != None && Injury_Engine_Engine.IsDowned(tortured)
            Debug.Notification(Injury_Engine_Main.NameOf(tortured) + " is down and can't be tortured")
        else
            Debug.Notification(Injury_Engine_Main.NameOf(torturer) + " can't start the torture")
        endif
    endif
EndFunction

Function TM_StopTorture(Actor initiator, Actor torturer)
    EndTorture(initiator, torturer)
EndFunction

; SexLab TargetMenu torture panel status (papyrusQuery):
; "<methods csv>|<role>|<torturer form id>|<victim form id>|<method>". role: "torturer", "tortured" or "" (methods are
; then a's own); for "tortured" the methods are its torturer's. Methods: MethodsFor ("!" = unavailable, greyed out).
; Form ids are 0 when there is none. Then "|<busy>" (BusyList) and "|<dom>" (DomWeapons of the methods' actor:
; allowed / forbidden / "", the panel's Allow / Disallow weapons button).
String Function TortureStatus(Actor a) global
    Injury_Engine_Actions acts = GetActions()
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if acts == None || t == None
        return ""
    endif
    Actor player = Game.GetPlayer()
    if a == None
        a = player ; a TargetMenu opened with no target
    endif
    String role = ""
    Actor torturer = None
    Actor victim = None
    String source = ""
    int i = t.SlotOf(a)
    if i >= 0
        role = "torturer"
        torturer = a
        victim = t.Slot(i).victim
        source = t.Slot(i).source
    else
        i = t.SlotOfVictim(a)
        if i >= 0
            role = "tortured"
            torturer = t.Slot(i).GetActorReference()
            victim = a
            source = t.Slot(i).source
        elseif a == player
            ; no target (or the player, who is not in a torture): the running torture nearest the player, as role
            ; "torturer" with its own torturer / victim (the panel takes the pair from those fields)
            i = t.NearestSlot(player)
            if i >= 0
                role = "torturer"
                torturer = t.Slot(i).GetActorReference()
                victim = t.Slot(i).victim
                source = t.Slot(i).source
            endif
        endif
    endif
    Actor methodsOf = a
    if role != ""
        methodsOf = torturer
    endif
    String status = acts.MethodsFor(methodsOf) + "|" + role + "|" + FormIdOf(torturer) + "|" + FormIdOf(victim) + "|" + acts.MethodOf(source) + "|" + BusyList(t) + "|" + acts.DomWeapons(methodsOf)
    Injury_Engine_Main m = Injury_Engine_Main.Get()
    if m != None && m.verbose_logging
        Trace("TortureStatus", "[v] " + a.GetDisplayName() + " -> " + status)
    endif
    return status
EndFunction

; SexLab TargetMenu torture panel "Allow weapons" button (papyrusQuery): gives a Diary of Mine slave DOM's "Hold
; weapons" permission (Injury_Engine_DOM.AllowWeapons, DOM's own setter), so whip and slap can be used, and answers
; with its new TortureStatus. Not a DOM slave without the permission: nothing changes.
String Function AllowWeapons(Actor a) global
    Injury_Engine_Actions acts = GetActions()
    if acts != None && a != None && acts.WeaponsForbidden(a)
        if Injury_Engine_DOM.AllowWeapons(a)
            Trace("AllowWeapons", a.GetDisplayName() + " may hold weapons now")
        else
            Trace("AllowWeapons", "Diary of Mine did not give " + a.GetDisplayName() + " the weapon permission", True)
        endif
    endif
    return TortureStatus(a)
EndFunction

; SexLab TargetMenu torture panel "Disallow weapons" button (papyrusQuery): takes DOM's "Hold weapons" permission back
; from a Diary of Mine slave (DOM's own setter: its weapons go back to its inventory bag) and answers with its new
; TortureStatus. Refused while a is torturing: DOM would strip the whip / DOMSlap mid-torture (the equip loop of
; WeaponsForbidden). Not a DOM slave with the permission: nothing changes.
String Function ForbidWeapons(Actor a) global
    Injury_Engine_Actions acts = GetActions()
    Injury_Engine_Torture t = Injury_Engine_Torture.Get()
    if acts != None && a != None && acts.DomWeapons(a) == "allowed"
        if t != None && t.IsTorturing(a)
            Trace("ForbidWeapons", Injury_Engine_Main.NameOf(a) + " is torturing: stop the torture first", True)
        elseif Injury_Engine_DOM.ForbidWeapons(a)
            Trace("ForbidWeapons", a.GetDisplayName() + " may no longer hold weapons")
        else
            Trace("ForbidWeapons", "Diary of Mine did not take the weapon permission from " + a.GetDisplayName(), True)
        endif
    endif
    return TortureStatus(a)
EndFunction

; Every actor in a running torture, "<form id>:torturing,<form id>:tortured,..." (the panel greys them out where
; BeginTorture would refuse them: a tortured actor as torturer, a torturing actor as tortured).
String Function BusyList(Injury_Engine_Torture t) global
    String out = ""
    int i = 0
    while i < t.SLOT_COUNT
        Injury_Engine_TortureSlot s = t.Slot(i)
        if s != None && s.active
            Actor torturer = s.GetActorReference()
            if torturer != None
                if out != ""
                    out += ","
                endif
                out += FormIdOf(torturer) + ":torturing"
            endif
            if s.victim != None
                if out != ""
                    out += ","
                endif
                out += FormIdOf(s.victim) + ":tortured"
            endif
        endif
        i += 1
    endwhile
    return out
EndFunction

String Function FormIdOf(Actor a) global
    if a == None
        return "0"
    endif
    return a.GetFormID() as String
EndFunction

;----------------------------------------------------------------------------------------------------
; Stop_Fighting.yaml (in combat): the speaker offers a truce; the decision model answers for the target
; (TruceDecision.cpp, template injury_engine/accept_truce). The player as target answers in a Yes / No message box.
;----------------------------------------------------------------------------------------------------
Function StopFighting(Actor speaker, Actor target)
    if speaker == None || speaker == Game.GetPlayer() || speaker.IsDead()
        return
    endif
    if target == None || target == speaker || target.IsDead()
        Trace("StopFighting", "no valid target: " + target)
        return
    endif
    Trace("StopFighting", speaker.GetDisplayName() + " offers " + target.GetDisplayName() + " to stop fighting")
    Injury_Engine_Engine.AskTruce(speaker, target, false) ; answer: mod event Injury_Engine_Truce
EndFunction

;----------------------------------------------------------------------------------------------------
; Stop_Fighting_by_Yielding.yaml (in combat): the speaker surrenders. It stands down and is calmed at once; the decision
; model answers for the target (template injury_engine/accept_surrender). The player as target answers in a Yes / No
; message box.
;----------------------------------------------------------------------------------------------------
Function StopFightingByYielding(Actor speaker, Actor target)
    if speaker == None || speaker == Game.GetPlayer() || speaker.IsDead()
        return
    endif
    if target == None || target == speaker || target.IsDead()
        Trace("StopFightingByYielding", "no valid target: " + target)
        return
    endif
    Trace("StopFightingByYielding", speaker.GetDisplayName() + " yields to " + target.GetDisplayName())
    Injury_Engine_Engine.StopFighting(speaker)
    Calm(speaker, target)
    speaker.SheatheWeapon()
    Injury_Engine_Engine.AskTruce(speaker, target, true) ; answer: mod event Injury_Engine_Truce
EndFunction

; Truce and surrender answers from the DLL (one per answered AskTruce; a repeat to the same target while one is
; waiting is ignored, one to another target is refused; refused when no decision could be asked).
Event OnTruce(String eventName, String strArg, Float numArg, Form sender)
    truces_again = True
    if truces_draining
        return ; the running drain goes round once more for this answer
    endif
    truces_draining = True
    while truces_again
        truces_again = False
        int n = Injury_Engine_Engine.TakeTruces()
        while n > 0
            Actor[] speakers = Injury_Engine_Engine.TruceSpeakers()
            Actor[] targets = Injury_Engine_Engine.TruceTargets()
            int[] accepted = Injury_Engine_Engine.TruceAccepted()
            int[] yields = Injury_Engine_Engine.TruceYields()
            int i = 0
            while i < n && i < speakers.Length && i < targets.Length && i < accepted.Length && i < yields.Length
                ApplyTruce(speakers[i], targets[i], accepted[i] != 0, yields[i] != 0)
                i += 1
            endwhile
            n = Injury_Engine_Engine.TakeTruces()
        endwhile
    endwhile
    truces_draining = False ; no call between the loop test and here, so no event can slip in unseen
EndEvent

; Truce refused: the speaker stands down (and its alarm), the target too if it is fighting the speaker; no Aggression
; change. Truce accepted: both stand down and every NPC involved is calmed (Aggression 0 for TRUCE_HOURS).
; Surrender (yielded): the speaker already stood down and is calmed. Accepted: the target stands down and is calmed
; too. Refused: the target is left alone and may keep attacking.
Function ApplyTruce(Actor speaker, Actor target, Bool accepted, Bool yielded)
    if speaker == None || target == None || speaker.IsDead()
        return
    endif
    Bool targetNpc = target != Game.GetPlayer() && !target.IsDead()
    Bool targetFights = targetNpc && target.GetCombatTarget() == speaker
    String text
    if yielded
        if accepted
            ; the first stop came before the answer (maybe while downed, where it may not last)
            Injury_Engine_Engine.StopFighting(speaker)
            if targetNpc
                Injury_Engine_Engine.StopFighting(target)
                Calm(target, speaker)
            endif
            GuardTruce(speaker, target)
            text = speaker.GetDisplayName() + " yields to " + target.GetDisplayName() + ", and " + target.GetDisplayName() + " accepts the surrender."
        else
            text = speaker.GetDisplayName() + " yields to " + target.GetDisplayName() + ", but " + target.GetDisplayName() + " refuses the surrender."
        endif
    else
        Injury_Engine_Engine.StopFighting(speaker)
        if targetNpc && (accepted || targetFights)
            Injury_Engine_Engine.StopFighting(target)
        endif
        if accepted
            Calm(speaker, target)
            if targetNpc
                Calm(target, speaker)
            endif
            GuardTruce(speaker, target)
            text = speaker.GetDisplayName() + " offers to stop fighting, and " + target.GetDisplayName() + " accepts. They lower their weapons."
        else
            text = speaker.GetDisplayName() + " offers to stop fighting, but " + target.GetDisplayName() + " refuses."
        endif
    endif
    Trace("ApplyTruce", text + " (target was fighting the speaker: " + targetFights + ")")
    String id = "truce_"
    if yielded
        id = "surrender_"
    endif
    Injury_Engine_Main.ShortEvent(text, speaker, target, "combat", id + speaker.GetFormID() + "_to_" + target.GetFormID(),         "injury_truce", (main.event_ttl * 1000.0) as int)
EndFunction

; Accepted truce or surrender: one end time for the DLL guard and both actors' saved truce (KEY_TRUCE_PARTNERS /
; KEY_TRUCE_PARTNER_UNTIL and KEY_TRUCE_UNTIL, which RestoreExpiredTruces notes again on load). A refused surrender never gets here, so it leaves
; no guard behind.
Function GuardTruce(Actor speaker, Actor target)
    Float untilTime = Utility.GetCurrentGameTime() + TRUCE_HOURS / 24.0
    Actor[] pair = new Actor[2]
    pair[0] = speaker
    pair[1] = target
    int i = 0
    while i < 2
        Actor a = pair[i]
        if a != Game.GetPlayer() && StorageUtil.HasFloatValue(a, KEY_TRUCE_AGGRESSION)
            SetPartner(a, pair[1 - i], untilTime)
            StorageUtil.SetFloatValue(a, KEY_TRUCE_UNTIL, untilTime)
        endif
        i += 1
    endwhile
    Injury_Engine_Engine.NoteTruce(speaker, target, untilTime)
EndFunction

; One saved truce of `a` with `other` (an actor may hold several, the player among them), ending at untilTime.
Function SetPartner(Actor a, Actor other, Float untilTime)
    int i = StorageUtil.FormListFind(a, KEY_TRUCE_PARTNERS, other)
    if i < 0
        StorageUtil.FormListAdd(a, KEY_TRUCE_PARTNERS, other, true)
        StorageUtil.FloatListAdd(a, KEY_TRUCE_PARTNER_UNTIL, untilTime, true)
    else
        StorageUtil.FloatListSet(a, KEY_TRUCE_PARTNER_UNTIL, i, untilTime)
    endif
EndFunction

Function RemovePartner(Actor a, Form other)
    int i = StorageUtil.FormListFind(a, KEY_TRUCE_PARTNERS, other)
    if i >= 0
        StorageUtil.FormListRemoveAt(a, KEY_TRUCE_PARTNERS, i)
        StorageUtil.FloatListRemoveAt(a, KEY_TRUCE_PARTNER_UNTIL, i)
    endif
EndFunction

Function ClearPartners(Actor a)
    StorageUtil.FormListClear(a, KEY_TRUCE_PARTNERS)
    StorageUtil.FloatListClear(a, KEY_TRUCE_PARTNER_UNTIL)
    StorageUtil.UnsetFormValue(a, KEY_TRUCE_WITH)
EndFunction

; Drops a's expired truces (and moves a pre-0.1.2 single partner into the lists); noteGuard: notes the DLL guard of
; every one left.
Function RefreshPartners(Actor a, Float now, Bool noteGuard)
    Form legacy = StorageUtil.GetFormValue(a, KEY_TRUCE_WITH)
    if legacy != None
        StorageUtil.UnsetFormValue(a, KEY_TRUCE_WITH)
        if legacy as Actor != None
            SetPartner(a, legacy as Actor, StorageUtil.GetFloatValue(a, KEY_TRUCE_UNTIL))
        endif
    endif
    int i = StorageUtil.FormListCount(a, KEY_TRUCE_PARTNERS) - 1
    while i >= 0
        Actor other = StorageUtil.FormListGet(a, KEY_TRUCE_PARTNERS, i) as Actor
        Float untilTime = StorageUtil.FloatListGet(a, KEY_TRUCE_PARTNER_UNTIL, i)
        if other == None || untilTime <= now
            StorageUtil.FormListRemoveAt(a, KEY_TRUCE_PARTNERS, i)
            StorageUtil.FloatListRemoveAt(a, KEY_TRUCE_PARTNER_UNTIL, i)
        elseif noteGuard
            Injury_Engine_Engine.NoteTruce(a, other, untilTime)
        endif
        i -= 1
    endwhile
EndFunction

; Aggression 0 until TRUCE_HOURS pass (or Start_Fighting involves the actor). The first saved value is kept. `other`
; is only for the trace: the guard partner is saved by GuardTruce once the truce is accepted.
Function Calm(Actor a, Actor other)
    if a == None || a == Game.GetPlayer()
        return
    endif
    if !StorageUtil.HasFloatValue(a, KEY_TRUCE_AGGRESSION)
        StorageUtil.SetFloatValue(a, KEY_TRUCE_AGGRESSION, a.GetBaseActorValue("Aggression"))
    endif
    StorageUtil.SetFloatValue(a, KEY_TRUCE_UNTIL, Utility.GetCurrentGameTime() + TRUCE_HOURS / 24.0)
    a.SetActorValue("Aggression", 0.0)
    StorageUtil.FormListAdd(self, KEY_TRUCE_LIST, a, false)
    if main.verbose_logging
        Trace("Calm", "[v] " + a.GetDisplayName() + " aggression 0 toward " + other + ", was " + StorageUtil.GetFloatValue(a, KEY_TRUCE_AGGRESSION))
    endif
EndFunction

Function RestoreAggression(Actor a)
    if a == None || !StorageUtil.HasFloatValue(a, KEY_TRUCE_AGGRESSION)
        return
    endif
    Float value = StorageUtil.GetFloatValue(a, KEY_TRUCE_AGGRESSION)
    a.SetActorValue("Aggression", value)
    StorageUtil.UnsetFloatValue(a, KEY_TRUCE_AGGRESSION)
    StorageUtil.UnsetFloatValue(a, KEY_TRUCE_UNTIL)
    ClearPartners(a)
    StorageUtil.FormListRemove(self, KEY_TRUCE_LIST, a, true)
    Trace("RestoreAggression", a.GetDisplayName() + " aggression back to " + value)
EndFunction

; From Setup (every load; `noteGuard`: the DLL's truce guard is noted again for active truces) and
; Main.OnUpdateGameTime (every hours_per_point game hours).
Function RestoreExpiredTruces(Bool noteGuard = False)
    Float now = Utility.GetCurrentGameTime()
    int i = StorageUtil.FormListCount(self, KEY_TRUCE_LIST) - 1
    while i >= 0
        Actor a = StorageUtil.FormListGet(self, KEY_TRUCE_LIST, i) as Actor
        if a == None
            StorageUtil.FormListRemoveAt(self, KEY_TRUCE_LIST, i)
        elseif StorageUtil.GetFloatValue(a, KEY_TRUCE_UNTIL, 0.0) <= now
            RestoreAggression(a)
        else
            RefreshPartners(a, now, noteGuard)
        endif
        i -= 1
    endwhile
EndFunction

;----------------------------------------------------------------------------------------------------
; Start_Fighting.yaml: no combat gate, so it also switches targets mid-fight. Ends a truce on either side and the
; torture calm between the pair first, so the fight is not stopped right away.
;----------------------------------------------------------------------------------------------------
Function StartFighting(Actor speaker, Actor target)
    if speaker == None || speaker == Game.GetPlayer() || speaker.IsDead()
        return
    endif
    if target == None || target == speaker || target.IsDead()
        Trace("StartFighting", "no valid target: " + target)
        return
    endif
    RestoreAggression(speaker)
    RestoreAggression(target)
    ; RestoreAggression drops both actors' saved truces with anyone: drop the DLL guards to match, and the two from
    ; every other calmed actor's saved partners, or those truces would be noted again on the next load
    Injury_Engine_Engine.ForgetTruces(speaker)
    Injury_Engine_Engine.ForgetTruces(target)
    int i = StorageUtil.FormListCount(self, KEY_TRUCE_LIST) - 1
    while i >= 0
        Actor other = StorageUtil.FormListGet(self, KEY_TRUCE_LIST, i) as Actor
        if other != None
            RemovePartner(other, speaker)
            RemovePartner(other, target)
        endif
        i -= 1
    endwhile
    Injury_Engine_Engine.ForgetCalm(speaker, target)
    speaker.StartCombat(target)
    String text = speaker.GetDisplayName() + " attacks " + target.GetDisplayName() + "."
    Trace("StartFighting", text)
    Injury_Engine_Main.ShortEvent(text, speaker, target, "combat", "fight_" + speaker.GetFormID() + "_to_" + target.GetFormID(), \
        "injury_combat", (main.event_ttl * 1000.0) as int)
EndFunction
