Scriptname Injury_Engine_Actions extends Quest

; LLM actions Torture_Target, Stop_Fighting, Stop_Fighting_by_Yielding and Start_Fighting. They are SkyrimNet YAML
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

; Torture_Target: real time an action started on its speaker (one action per speaker at a time; older than
; ACTION_MAX, or in the future (a new game process), it is left over from an action a load cut short)
String Property KEY_ACTION_START = "injury_engine.action_start" AutoReadOnly
Float Property ACTION_MAX = 60.0 AutoReadOnly
; Torture_Target lent the speaker a padded whip (int 1) and the weapon it held before (form); the lent-to actors are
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

; Torture_Target.yaml (out of combat). type: whip|pinch|slap|pull|punch; strikes: 1..10, clamped to max_strikes.
; Hand torture needs no item, so the whip requirement only matters once the type is chosen.
Function TortureTarget(Actor speaker, Actor target, String type, String strikeCount)
    Injury_Engine_Main whip_main = main
    if whip_main == None || speaker == None || speaker == Game.GetPlayer() || speaker.IsDead() || speaker.IsInCombat()
        Trace("TortureTarget", "speaker can't torture now: " + speaker)
        return
    endif
    if target == None || target == speaker || target.IsDead()
        Trace("TortureTarget", "no valid target: " + target)
        return
    endif
    String source = SourceOfType(type)
    if source == "" || !Injury_Engine_Engine.IsTorture(source)
        Trace("TortureTarget", "unknown or unloaded type '" + type + "', using whip")
        source = whip_main.SOURCE_WHIP
    endif
    int strikes = strikeCount as int
    if strikes < 1
        strikes = 3
    endif
    if strikes > whip_main.max_strikes ; the cap holds for the default too
        strikes = whip_main.max_strikes
    endif
    Bool whipping = source == whip_main.SOURCE_WHIP
    if ActionRunning(speaker)
        Trace("TortureTarget", speaker.GetDisplayName() + " is already torturing, ignored")
        return
    endif
    StorageUtil.SetFloatValue(speaker, KEY_ACTION_START, Utility.GetCurrentRealTime())

    Weapon whip = whip_main.PaddedWhip
    Bool given = StorageUtil.GetIntValue(speaker, KEY_WHIP_LENT) == 1 ; a whip an earlier action lent is still ours
    Weapon previous = None
    if whipping
        if given
            previous = StorageUtil.GetFormValue(speaker, KEY_WHIP_PREVIOUS) as Weapon
        else
            if speaker.GetItemCount(whip) < 1
                if whip_main.require_whip
                    StorageUtil.UnsetFloatValue(speaker, KEY_ACTION_START)
                    String noWhip = Injury_Engine_Engine.ActionText(whip_main.SOURCE_WHIP, "action.no_whip", speaker, target, 0)
                    Injury_Engine_Main.ShortEvent(noWhip, speaker, target, "torture", "whip_lash_no_whip_" + speaker.GetFormID(), "whip_lash", (whip_main.event_ttl * 1000.0) as int)
                    return
                endif
                given = true
            endif
            previous = speaker.GetEquippedWeapon(false)
            if given
                StorageUtil.SetIntValue(speaker, KEY_WHIP_LENT, 1)
                StorageUtil.SetFormValue(speaker, KEY_WHIP_PREVIOUS, previous)
                StorageUtil.FormListAdd(self, KEY_WHIP_LENT_LIST, speaker, false)
                speaker.AddItem(whip, 1, true)
            endif
        endif
    endif

    Trace("TortureTarget", speaker.GetDisplayName() + " -> " + target.GetDisplayName() + " " + source + " strikes:" + strikes + " given:" + given)
    StorageUtil.SetIntValue(speaker, whip_main.KEY_IN_ACTION, 1)
    StorageUtil.SetFloatValue(speaker, whip_main.KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())

    if whipping
        speaker.EquipItem(whip, false, true)
    endif
    if speaker.GetDistance(target) > 120.0
        speaker.PathToReference(target, 1.0)
    endif
    speaker.SetAngle(0.0, 0.0, speaker.GetAngleZ() + speaker.GetHeadingAngle(target))
    if whipping
        speaker.DrawWeapon()
    endif
    Utility.Wait(1.0)

    int done = 0
    while done < strikes && !target.IsDead() && !speaker.IsDead()
        ; the flag stays fresh while strikes come (LashEffect ignores a stale one: a load drops this stack mid-wait)
        StorageUtil.SetFloatValue(speaker, whip_main.KEY_IN_ACTION_TIME, Utility.GetCurrentRealTime())
        int code
        if whipping
            Debug.SendAnimationEvent(speaker, "attackStart")
            Utility.Wait(0.45)
            code = whip_main.Lash(speaker, target)
        else
            ; by hand: no real swing (it would land as real damage and start a fight); the type's animation, if any
            code = whip_main.Torture(speaker, target, source)
        endif
        done += 1
        if whip_main.verbose_logging
            Trace("TortureTarget", "[v] " + source + " strike " + done + "/" + strikes + " code:" + code \
                + " distance:" + (speaker.GetDistance(target) / whip_main.UNITS_PER_METER) + "m")
        endif
        Utility.Wait(0.75)
    endwhile

    Utility.Wait(0.5) ; let a late enchantment hit from the last swing see the in-action flag
    StorageUtil.UnsetIntValue(speaker, whip_main.KEY_IN_ACTION)
    StorageUtil.UnsetFloatValue(speaker, whip_main.KEY_IN_ACTION_TIME)
    if whipping
        speaker.SheatheWeapon()
        if given
            ReturnWhip(speaker, whip, previous)
        elseif previous != None && previous != whip
            speaker.EquipItem(previous, false, true)
        else
            speaker.UnequipItem(whip, false, true)
        endif
    endif
    StorageUtil.UnsetFloatValue(speaker, KEY_ACTION_START)
EndFunction

; True while a Torture_Target action runs on speaker (started less than ACTION_MAX real seconds ago).
Bool Function ActionRunning(Actor speaker)
    if !StorageUtil.HasFloatValue(speaker, KEY_ACTION_START)
        return False
    endif
    Float age = Utility.GetCurrentRealTime() - StorageUtil.GetFloatValue(speaker, KEY_ACTION_START)
    return age >= 0.0 && age < ACTION_MAX
EndFunction

; Takes back the padded whip Torture_Target lent the speaker and re-equips the weapon it held before.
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
    StorageUtil.FormListRemove(self, KEY_WHIP_LENT_LIST, speaker, true)
EndFunction

; From Setup (every load): a whip lent by an action that is no longer running (a load cut it short) goes back.
Function ReturnLentWhips()
    Weapon whip = None
    if main != None
        whip = main.PaddedWhip
    endif
    int i = StorageUtil.FormListCount(self, KEY_WHIP_LENT_LIST) - 1
    while i >= 0
        Actor a = StorageUtil.FormListGet(self, KEY_WHIP_LENT_LIST, i) as Actor
        if a == None
            StorageUtil.FormListRemoveAt(self, KEY_WHIP_LENT_LIST, i)
        elseif !ActionRunning(a)
            Trace("ReturnLentWhips", "taking back the padded whip lent to " + a.GetDisplayName())
            ReturnWhip(a, whip, StorageUtil.GetFormValue(a, KEY_WHIP_PREVIOUS) as Weapon)
            StorageUtil.UnsetFloatValue(a, KEY_ACTION_START)
            if main != None
                StorageUtil.UnsetIntValue(a, main.KEY_IN_ACTION)
                StorageUtil.UnsetFloatValue(a, main.KEY_IN_ACTION_TIME)
            endif
        endif
        i -= 1
    endwhile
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
