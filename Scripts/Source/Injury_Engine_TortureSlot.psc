Scriptname Injury_Engine_TortureSlot extends ReferenceAlias

; One running torture (Injury_Engine_Torture, alias Torturer0..4). The alias holds the torturer; the victim, the
; injury source and the rest are saved here. The strikes run in the DLL (Engine.StartStrikes): whip / slap / punch swing
; again the moment the last swing ends (attackStop), the whip's HitFrame queues a lash for Main.OnLashQueue, fire /
; frost / shock hold the Torture spell's beam until Magicka runs out and start again at half Magicka. This slot is the
; supervisor: every CHAIN_POLL it checks the stop reasons and the reach, keeps the hands armed and the chain running.
; The hold package (Wait + WeaponDrawn) is on from Begin to Finish, so the weapon stays out on the walk too; the walk is
; Actions.Approach (KeepOffsetFromActor, straight at the victim), a walk that gets stuck ends in Actions.TeleportNear, and a
; victim out of reach mid-strikes (up to DRIFT_FACTOR x reach) is closed by the DLL chain itself: it glides the torturer
; straight in (no walk, which circled, 2026-11-28); farther, the chain sends Injury_Engine_Close (OnTortureClose walks). Actions.ArmTorture
; equips and draws at the start, Actions.DisarmTorture gives the hands back. Hits go through the usual torture scene,
; so start / again / switch lines need nothing here. The victim cowers (Actions.HoldVictim / KeepCowering) and a
; collapse into torture bleedout ends the torture. A short torture (YAML hits "few", max_swings > 0) ends by itself
; ("done") after max_swings strikes, or for spells after max_swings x FEW_CAST_SECONDS of casting in reach.

Float Property CHAIN_POLL = 0.5 AutoReadOnly ; while striking (the DLL swings; this only supervises)
Float Property APPROACH_POLL = 0.5 AutoReadOnly ; while walking over
Float Property MAX_STEP = 30.0 AutoReadOnly ; a longer gap between ticks is a load or a new game process
Float Property COMBAT_GRACE = 2.0 AutoReadOnly ; combat this long in a row ends the torture (the DLL calm stops a torture-started fight at once)
Float Property DRIFT_FACTOR = 2.0 AutoReadOnly ; while striking, up to StrikeReach * this the DLL glides the torturer in (StrikeChain kDriftFactor)
Float Property FEW_CAST_SECONDS = 1.0 AutoReadOnly ; a short spell torture casts this long (in reach) per strike

Bool Property active = False Auto Hidden
; Finish is still running (it waits for the last swing): FreeSlot does not hand the slot out yet.
Bool Property finishing = False Auto Hidden
Actor Property victim = None Auto Hidden
Actor Property initiator = None Auto Hidden
String Property source = "" Auto Hidden
Float Property elapsed = 0.0 Auto Hidden
Float Property last_tick = 0.0 Auto Hidden
Bool Property ticking = False Auto Hidden
Bool Property holding = False Auto Hidden ; within reach and striking (the DLL chain runs)
Float Property approach_start = 0.0 Auto Hidden ; real time the current walk began (0 = not walking)
Float Property approach_best = 0.0 Auto Hidden ; closest distance of the current walk
Float Property approach_since = 0.0 Auto Hidden ; real time of the walk's last progress
Float Property combat_since = 0.0 Auto Hidden ; real time either actor was first seen in combat (0 = neither)
; a short torture (YAML hits "few"): max_swings strikes, then it ends ("done"); 0 = until stopped
Int Property max_swings = 0 Auto Hidden
Int Property swings_done = 0 Auto Hidden ; swings of earlier chains (a walk-away stops the chain)
Float Property cast_time = 0.0 Auto Hidden ; spells: casting time in reach (the chain counts no swings for spells)
Bool Property chain_seen = False Auto Hidden ; the current chain has been seen striking
Int Property chain_swings = 0 Auto Hidden ; the current chain's last seen SwingCount (it reads 0 once the chain is gone)
; a strike reached the victim (Engine.HasLanded, latched); none within Main.torture_start_seconds of Begin: "gave_up"
Bool Property landed = False Auto Hidden
Package Property last_foreign_package = None Auto Hidden ; another package last seen running on the torturer (traced once)
Scene Property last_scene = None Auto Hidden ; the torturer's scene last stopped (traced once)
Scene Property last_victim_scene = None Auto Hidden ; the victim's scene last stopped (traced once)
; the torturer or the victim was a bard: BardSongs.StopAllSongs was called (traced once); Finish lets the bard play again
Actor Property stopped_bard = None Auto Hidden
; Finish("restart") (a method / victim switch) hands its stopped bard to the Begin that follows on this slot, so the
; songs stay stopped (2026-12-12: ResumeBard on the switch made Sven play again; he sheathed and the new Begin had to
; stop two more songs)
Actor Property restart_bard = None Auto Hidden
; counts Begin calls: a Tick that yielded across a Finish / Begin (another thread) sees a new run and stops before it
; walks or strikes (2026-12-12: a tick running during Finish("restart") started a punch chain on the old victim, Nina,
; and Sven swung the newly lent whip at her for 4 s before the new run's chain turned him to Coralyn)
Int Property run_id = 0 Auto Hidden

Injury_Engine_Torture Function Owner()
    return GetOwningQuest() as Injury_Engine_Torture
EndFunction

Injury_Engine_Main Function GetMain()
    return Injury_Engine_Torture.GetMain()
EndFunction

Injury_Engine_Actions Function GetActions()
    return Injury_Engine_Actions.GetActions()
EndFunction

; Fills this slot and starts striking. akMaxSwings > 0: a short torture of that many strikes. False (slot left empty)
; when the torture can't start.
Bool Function Begin(Actor akInitiator, Actor torturer, Actor akVictim, String akSource, Int akMaxSwings = 0)
    Injury_Engine_Main m = GetMain()
    Injury_Engine_Torture t = Owner()
    Actor carried = restart_bard
    restart_bard = None
    stopped_bard = None
    if m == None || t == None || torturer == None || akVictim == None || torturer == akVictim
        stopped_bard = carried
        ResumeBard()
        return False
    endif
    if carried != None && (carried == torturer || carried == akVictim)
        BardSongsScript bards = BardQuest()
        if bards != None && IsBard(bards, carried)
            stopped_bard = carried
            bards.StopAllSongs() ; before anything can end a scene: its fragment would start the next song
            Injury_Engine_Torture.Trace("scene", carried.GetDisplayName() + " is a bard, songs stay stopped (restart)")
        endif
    elseif carried != None ; the bard is not in the new torture: it plays again
        stopped_bard = carried
        ResumeBard()
    endif
    run_id += 1
    ForceRefTo(torturer)
    victim = akVictim
    initiator = akInitiator
    source = akSource
    elapsed = 0.0
    last_tick = Utility.GetCurrentRealTime()
    ticking = False
    max_swings = akMaxSwings
    if max_swings < 0
        max_swings = 0
    endif
    swings_done = 0
    cast_time = 0.0
    chain_seen = False
    chain_swings = 0
    landed = False
    last_foreign_package = None
    last_scene = None
    last_victim_scene = None
    Injury_Engine_Engine.ResetLanded(torturer)

    if !GetActions().ArmTorture(torturer, victim, source)
        ResumeBard()
        Clear()
        victim = None
        initiator = None
        source = ""
        return False
    endif
    active = True

    torturer.AddToFaction(t.TorturerFaction())
    victim.AddToFaction(t.TorturedFaction())
    holding = False ; the first tick strikes or walks the torturer over (Tick)
    approach_start = 0.0
    combat_since = 0.0
    RegisterForModEvent("Injury_Engine_Close", "OnTortureClose")
    StopScenes(torturer) ; a scene's package beats the hold override
    ActorUtil.AddPackageOverride(torturer, t.HoldPackage(), 100, 1) ; WeaponDrawn: out until Finish, on the walk too
    torturer.EvaluatePackage()
    GetActions().HoldVictim(victim) ; holds still and cowers until Finish (NPC victims)
    StorageUtil.SetIntValue(torturer, m.KEY_IN_ACTION, 1)
    StorageUtil.SetFloatValue(torturer, m.KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())
    Injury_Engine_Torture.Trace("Begin", Injury_Engine_Main.NameOf(initiator) + ": " + torturer.GetDisplayName() + " -> " \
        + victim.GetDisplayName() + " " + source + " strikes:" + max_swings + " slot alias " + GetID())
    RegisterForSingleUpdate(0.5)
    return True
EndFunction

Event OnUpdate()
    if !active || ticking
        return
    endif
    ticking = True
    Float delay = Tick()
    ticking = False
    if active
        RegisterForSingleUpdate(delay)
    endif
EndEvent

; A Finish (or a Finish and the next Begin) ran on another thread while this tick yielded.
Bool Function Stale(Int run)
    return !active || run != run_id
EndFunction

; One step of the torture; returns the delay until the next one.
Float Function Tick()
    Injury_Engine_Main m = GetMain()
    Int run = run_id
    Actor torturer = GetActorReference()
    if !landed && torturer != None && Injury_Engine_Engine.HasLanded(torturer)
        landed = True
    endif
    String why = StopReason(m, torturer)
    if why != ""
        Finish(why)
        return APPROACH_POLL
    endif
    KeepHold(torturer)
    Float now = Utility.GetCurrentRealTime()
    Float step = now - last_tick
    if step < 0.0 || step > MAX_STEP
        step = APPROACH_POLL
    endif
    elapsed += step
    last_tick = now
    ; locals: a Finish (Stop) during a strike clears the properties
    Actor target = victim
    String src = source

    Injury_Engine_Actions acts = GetActions()
    Spell torture_spell = acts.TortureSpellFor(src)
    if max_swings > 0 && torture_spell == None && FewStrikesDone(torturer)
        Finish("done")
        return APPROACH_POLL
    endif
    acts.KeepCowering(target) ; a stagger or getting up breaks the loop; nothing while downed
    Float reach = acts.StrikeReach(src)
    Float distance = torturer.GetDistance(target)
    if Stale(run)
        return APPROACH_POLL
    endif
    if distance > reach
        ; striking and only pushed back a little (the victim's flinch): the DLL chain pauses itself above reach and
        ; sent Injury_Engine_Close (OnTortureClose); keep the chain and the stance, step in
        Bool drift = holding && distance <= reach * DRIFT_FACTOR
        if holding && !drift
            Injury_Engine_Engine.StopStrikes(torturer)
            EndChain()
            holding = False
        endif
        if !drift && !torturer.IsWeaponDrawn()
            torturer.DrawWeapon()
        endif
        WalkStep(acts, torturer, target, reach, distance, now, !drift) ; drift: the DLL glides the torturer in
        if m.verbose_logging
            String what = " approaching "
            if drift
                what = " stepping in to "
            endif
            m.Verbose("TortureSlot", "[v] " + torturer.GetDisplayName() + what + target.GetDisplayName() \
                + " distance:" + (distance / m.UNITS_PER_METER) + "m best:" + (approach_best / m.UNITS_PER_METER) \
                + "m walking:" + (now - approach_start) + "s")
        endif
        if drift
            StorageUtil.SetFloatValue(torturer, m.KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())
            return CHAIN_POLL
        endif
        return APPROACH_POLL
    endif
    if approach_start > 0.0 ; arrived (a walk or a step in)
        acts.StopApproach(torturer)
        approach_start = 0.0
    endif
    if max_swings > 0 && torture_spell != None
        if holding ; was in reach (casting) since the last tick
            cast_time += step
        endif
        if cast_time >= max_swings * FEW_CAST_SECONDS
            Finish("done")
            return APPROACH_POLL
        endif
    endif
    holding = True
    StorageUtil.SetFloatValue(torturer, m.KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())
    acts.EnsureArmed(torturer, src) ; NPCs re-equip their own weapons on their own
    int left = 0 ; until stopped
    if max_swings > 0 && torture_spell == None
        left = max_swings - swings_done
        if left < 1
            left = 1
        endif
    endif
    if Stale(run)
        return APPROACH_POLL
    endif
    Injury_Engine_Engine.StartStrikes(torturer, target, src == m.SOURCE_WHIP, torture_spell, reach, left) ; no-op when running
    if m.verbose_logging
        String count = " swings:" + Injury_Engine_Engine.SwingCount(torturer)
        if max_swings > 0 && torture_spell != None
            count = " cast:" + cast_time + "s/" + (max_swings * FEW_CAST_SECONDS) + "s"
        elseif max_swings > 0
            count = " swings:" + (swings_done + chain_swings) + "/" + max_swings
        endif
        m.Verbose("TortureSlot", "[v] " + torturer.GetDisplayName() + " -> " + target.GetDisplayName() + " " + src \
            + count + " distance:" + (distance / m.UNITS_PER_METER) + "m elapsed:" + elapsed + " drawn:" + torturer.IsWeaponDrawn() \
            + " landed:" + landed + " package:" + torturer.GetCurrentPackage())
    endif
    return CHAIN_POLL
EndFunction

; The hold package (Wait + WeaponDrawn) must be the one running: 2026-12-12 Sven (Riverwood) drummed in the bard scene
; SF_BardSongsInstrumentalDrum, whose package beats any ActorUtil override; he sheathed the lent whip between swings,
; cut every swing short (no HitFrame) and walked off. Scenes of the torturer and the victim are stopped every tick (the
; bard quest restarts its songs); when another package still runs, the override is added again and re-evaluated once
; per package change.
Function KeepHold(Actor torturer)
    if torturer == None
        return
    endif
    StopScenes(torturer)
    Package hold = Owner().HoldPackage()
    Package running = torturer.GetCurrentPackage()
    if running == hold || hold == None
        return
    endif
    if running == last_foreign_package
        return ; re-applied for this package already; a re-evaluation every tick could cut the swings short itself
    endif
    last_foreign_package = running
    Injury_Engine_Torture.Trace("KeepHold", torturer.GetDisplayName() + " runs " + running + " scene:" \
        + torturer.GetCurrentScene() + ", hold re-applied")
    ActorUtil.AddPackageOverride(torturer, hold, 100, 1)
    torturer.EvaluatePackage()
EndFunction

; Stops the scene the torturer or the victim is in (a scene's package beats the hold / still overrides).
Function StopScenes(Actor torturer)
    Scene s = torturer.GetCurrentScene()
    if s != None && s != last_scene
        last_scene = s
        StopScene(torturer, s, "torturer")
    elseif s != None
        StopScene(torturer, s, "")
    endif
    if victim == None
        return
    endif
    s = victim.GetCurrentScene()
    if s != None && s != last_victim_scene
        last_victim_scene = s
        StopScene(victim, s, "victim")
    elseif s != None
        StopScene(victim, s, "")
    endif
EndFunction

; role "": the same scene again, stopped without a trace. A bard's song scene restarts itself: its end fragment calls
; BardSongsScript.PlaySong(ChangeSettings = False), which starts the next song unless StopSong is set (2026-12-12 Sven
; went through lute, flute, drum and drinking songs every 2-3 s, sheathing between swings; each draw with empty hands
; equipped his knife). StopAllSongs sets StopSong, as vanilla's "stop playing" dialogue does.
Function StopScene(Actor a, Scene s, String role)
    if role != ""
        Injury_Engine_Torture.Trace("scene", a.GetDisplayName() + " (" + role + ") was in " + s + ", stopped")
    endif
    BardSongsScript bards = BardQuest()
    if bards != None && IsBard(bards, a)
        if stopped_bard != a
            Injury_Engine_Torture.Trace("scene", a.GetDisplayName() + " is a bard, bard songs stopped")
        endif
        stopped_bard = a
        bards.StopAllSongs()
    endif
    if s.IsPlaying()
        s.Stop()
    endif
    a.EvaluatePackage()
EndFunction

; Skyrim.esm quest BardSongs (script BardSongsScript): plays the songs of every bard; None if absent.
BardSongsScript Function BardQuest() global
    return Quest.GetQuest("BardSongs") as BardSongsScript
EndFunction

; True when a plays in BardSongs (bard or second bard, song or instrumental alias).
Bool Function IsBard(BardSongsScript bards, Actor a) global
    if a == None
        return False
    endif
    return IsAliasRef(bards.BardSongs_Bard, a) || IsAliasRef(bards.BardSongsInstrumental_Bard, a) \
        || IsAliasRef(bards.BardSongs_Bard2, a) || IsAliasRef(bards.BardSongsInstrumental_Bard2, a)
EndFunction

Bool Function IsAliasRef(ReferenceAlias ra, Actor a) global
    return ra != None && ra.GetReference() == a
EndFunction

; Finish: the bard whose songs this torture stopped plays again (vanilla's PlaySongRequest; it aborts for a follower or
; an actor without 3D).
Function ResumeBard()
    Actor bard = stopped_bard
    stopped_bard = None
    if bard == None || bard.IsDead() || !bard.Is3DLoaded()
        return
    endif
    BardSongsScript bards = BardQuest()
    if bards != None && IsBard(bards, bard)
        Injury_Engine_Torture.Trace("scene", bard.GetDisplayName() + " plays again")
        bards.PlaySongRequest(bard)
    endif
EndFunction

; One step of a walk (or a step in): re-aims the approach, or teleports when the walk is stuck, slow or too far.
Function WalkStep(Injury_Engine_Actions acts, Actor torturer, Actor target, Float reach, Float distance, Float now, Bool walk = True)
    String teleport = ""
    if approach_start <= 0.0 ; a new walk
        approach_start = now
        approach_best = distance
        approach_since = now
        if acts.TooFarToWalk(torturer, target)
            teleport = "far"
        endif
    elseif distance < approach_best - acts.STUCK_PROGRESS
        approach_best = distance
        approach_since = now
    elseif now - approach_since >= acts.STUCK_SECONDS
        teleport = "stuck"
    elseif now - approach_start >= acts.APPROACH_MAX
        teleport = "slow"
    endif
    if teleport != "" && torturer != Game.GetPlayer()
        acts.TeleportNear(torturer, target, reach, teleport)
        approach_start = 0.0
    elseif walk
        ; never a latent PathToReference here: on a follower it can never return and blocks every later tick
        acts.Approach(torturer, target, reach)
    elseif approach_start == now
        acts.StopApproach(torturer) ; a glide (StrikeChain): no walk may pull the torturer around
    endif
EndFunction

; The DLL strike chain found the victim out of reach before a swing: step in now, not at the next tick.
Event OnTortureClose(String eventName, String strArg, Float numArg, Form sender)
    Actor torturer = GetActorReference()
    if !active || torturer == None || sender != torturer || victim == None
        return
    endif
    Injury_Engine_Actions acts = GetActions()
    Float reach = acts.StrikeReach(source)
    Float distance = torturer.GetDistance(victim)
    if distance > reach
        WalkStep(acts, torturer, victim, reach, distance, Utility.GetCurrentRealTime())
    endif
EndEvent

; A short melee torture: True once its strikes are over (the DLL chain, started with the strikes left, ends itself after
; the last one). Notes the running chain's swing count, which SwingCount no longer reports once the chain is gone.
Bool Function FewStrikesDone(Actor torturer)
    if swings_done >= max_swings
        return True
    endif
    ; only while holding (in reach, StartStrikes sent): right after a walk-away StopStrikes (an SKSE task) the old
    ; chain may still be listed for a moment
    if holding && Injury_Engine_Engine.IsStriking(torturer)
        chain_seen = True
        chain_swings = Injury_Engine_Engine.SwingCount(torturer)
        return False
    endif
    return chain_seen ; seen striking and now gone: the last strike is over
EndFunction

; The slot stopped the chain (a walk-away, a load): its swings count toward a short torture's strikes.
Function EndChain()
    swings_done += chain_swings
    chain_swings = 0
    chain_seen = False
EndFunction

; "" while the torture may go on, else why it ends.
String Function StopReason(Injury_Engine_Main m, Actor torturer)
    if m == None || torturer == None || victim == None
        return "gone"
    endif
    ; a torture punch can start a fight for a moment before the DLL calm stops it: only lasting combat ends it
    if torturer.IsInCombat() || victim.IsInCombat()
        Float now = Utility.GetCurrentRealTime()
        if combat_since <= 0.0 || now < combat_since
            combat_since = now
        elseif now - combat_since >= COMBAT_GRACE
            return "combat"
        endif
    else
        combat_since = 0.0
    endif
    ; the victim cowers while tortured and a collapse (torture bleedout) ends the torture; the victim stays down
    ; (ReleaseVictim sends no idle to a downed victim) until the DLL lets it up
    if torturer.IsDead() || victim.IsDead()
        return "dead"
    elseif Injury_Engine_Engine.IsDowned(victim)
        return "collapsed"
    elseif !torturer.Is3DLoaded() || !victim.Is3DLoaded()
        return "unloaded"
    elseif m.torture_max_seconds > 0.0 && elapsed >= m.torture_max_seconds
        return "time"
    elseif !landed && m.torture_start_seconds > 0.0 && elapsed >= m.torture_start_seconds
        return "gave_up" ; no strike reached the victim since Begin (walk included)
    endif
    return ""
EndFunction

; Ends the torture: packages, factions, whip and in-action flags go back, the slot empties.
Function Finish(String reason)
    if !active
        return
    endif
    active = False
    finishing = True
    UnregisterForUpdate()
    Injury_Engine_Main m = GetMain()
    Injury_Engine_Torture t = Owner()
    Actor torturer = GetActorReference()
    Injury_Engine_Torture.Trace("Finish", Injury_Engine_Main.NameOf(torturer) + " -> " + Injury_Engine_Main.NameOf(victim) \
        + " " + source + " reason:" + reason + " elapsed:" + elapsed)
    if torturer != None
        Injury_Engine_Engine.StopStrikes(torturer)
        torturer.InterruptCast()
        torturer.ClearKeepOffsetFromActor()
        ActorUtil.RemovePackageOverride(torturer, t.HoldPackage())
        holding = False
        torturer.RemoveFromFaction(t.TorturerFaction())
        if m != None
            StorageUtil.UnsetIntValue(torturer, m.KEY_IN_ACTION)
            StorageUtil.UnsetFloatValue(torturer, m.KEY_IN_ACTION_TIME)
        endif
        ; the last swing may still be in the air (StopStrikes is an SKSE task, the chain may have sent one more
        ; attackStart): swapping the hands now makes it land with the torturer's own weapon, a real hit that starts a fight
        Utility.Wait(0.2)
        Float waited = 0.2
        while waited < 2.0 && Injury_Engine_Engine.IsSwinging(torturer)
            Utility.Wait(0.1)
            waited += 0.1
        endwhile
        if waited > 0.25
            Injury_Engine_Torture.Trace("Finish", Injury_Engine_Main.NameOf(torturer) + " swing ended after " + waited + "s")
        endif
        Injury_Engine_Actions acts = GetActions()
        if acts != None
            acts.DisarmTorture(torturer)
        endif
        torturer.EvaluatePackage()
        ; a late hit the wait missed: the pair does not fight over it
        if victim != None && (torturer.GetCombatTarget() == victim || victim.GetCombatTarget() == torturer)
            Injury_Engine_Torture.Trace("Finish", Injury_Engine_Main.NameOf(torturer) + " and " + Injury_Engine_Main.NameOf(victim) \
                + " were fighting after the torture: stopped")
            Injury_Engine_Engine.StopFighting(torturer)
            Injury_Engine_Engine.StopFighting(victim)
        endif
    endif
    if victim != None
        victim.RemoveFromFaction(t.TorturedFaction())
        Injury_Engine_Actions releaser = GetActions()
        if releaser != None
            releaser.ReleaseVictim(victim) ; active is False already: kept only when another torture holds it
        endif
    endif
    UnregisterForModEvent("Injury_Engine_Close")
    if reason == "restart" ; the Begin that follows keeps the songs stopped
        restart_bard = stopped_bard
        stopped_bard = None
    else
        ResumeBard() ; after the hold / still overrides are gone
    endif
    if reason == "gave_up" && initiator == Game.GetPlayer() && torturer != None && victim != None
        Debug.Notification(torturer.GetDisplayName() + " could not start torturing " + victim.GetDisplayName() + ".")
    endif
    Actor endedVictim = victim
    String endedSource = source
    victim = None
    initiator = None
    source = ""
    Clear()
    finishing = False
    Injury_Engine_Actions narrator = GetActions()
    if narrator != None
        narrator.NarrateTorture("end", torturer, endedVictim, endedSource, reason) ; stop / time only
    endif
EndFunction

; On load: a torture whose actors are gone ends; a live one gets its update back if it was lost.
Function Validate()
    if !active
        finishing = False ; saved mid-Finish: the load cut it short
        if GetActorReference() != None
            Clear()
        endif
        if restart_bard != None ; saved between a restart's Finish and its Begin: the bard plays again
            stopped_bard = restart_bard
            restart_bard = None
            ResumeBard()
        endif
        return
    endif
    if GetActorReference() == None || victim == None
        Finish("gone")
        return
    endif
    Injury_Engine_Actions acts = GetActions()
    ; an older save's pinch / pull torture, or a method the torturer can no longer use (a Diary of Mine slave without
    ; weapon permission, a forgotten spell)
    if acts != None && (!acts.IsAnimated(source) || !acts.SourceAvailable(GetActorReference(), source))
        String old = source
        source = acts.FirstAvailableSource(GetActorReference())
        acts.ArmTorture(GetActorReference(), victim, source)
        Injury_Engine_Torture.Trace("Validate", GetActorReference().GetDisplayName() + ": can't use " + old + ", now " + source)
    endif
    ; the approach (KeepOffsetFromActor) and the DLL strike chain are not saved; the hold override is (ActorUtil). The
    ; next tick walks (a new walk: stuck checks start over) or starts the chain again.
    ActorUtil.AddPackageOverride(GetActorReference(), Owner().HoldPackage(), 100, 1)
    if acts != None
        acts.HoldVictim(victim) ; the override is saved, the cower idle is not
    endif
    RegisterForModEvent("Injury_Engine_Close", "OnTortureClose") ; mod event registrations are not saved
    EndChain() ; the chain is gone: its swings count, the next one swings what is left
    last_foreign_package = None ; trace the running package again after a load
    last_scene = None
    last_victim_scene = None
    ; landed stays (saved); the DLL's landed record is gone after a load (StrikeChain::Reset), the next strike sets it
    holding = False
    approach_start = 0.0
    combat_since = 0.0
    ticking = False
    last_tick = Utility.GetCurrentRealTime()
    RegisterForSingleUpdate(0.5)
EndFunction

Event OnDeath(Actor akKiller)
    Finish("dead")
EndEvent

Event OnUnload()
    Finish("unloaded")
EndEvent
