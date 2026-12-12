Scriptname Injury_Engine_Torture extends Quest

; Running tortures (quest Injury_Engine_Torture 0x826): one torturer per slot, alias Torturer0..4 (alias ids 0..4,
; script Injury_Engine_TortureSlot). A torture goes on until it is stopped (TortureStops actions, the SexLab TargetMenu
; torture panel), the victim dies, either side fights, the torturer unloads, or the time cap runs out.
; The slots, their state and their update registration are saved with the game, so a torture continues after a load.

Int Property SLOT_COUNT = 5 AutoReadOnly
; Factions while a torture runs (YAML eligibility: is_in_faction)
Int Property FORM_TORTURER_FACTION = 0x829 AutoReadOnly
Int Property FORM_TORTURED_FACTION = 0x82A AutoReadOnly
; Package overrides (ActorUtil, priority 100): the torturer stays by the victim, an NPC victim holds still
Int Property FORM_HOLD_PACKAGE = 0x827 AutoReadOnly
Int Property FORM_STILL_PACKAGE = 0x828 AutoReadOnly

Function Trace(String func, String msg, Bool notification=False) global
    Debug.Trace("[Injury_Engine_Torture] " + func + ": " + msg)
    if notification
        Debug.Notification(msg)
    endif
EndFunction

Injury_Engine_Torture Function Get() global
    return Game.GetFormFromFile(0x826, "Injury_Engine.esp") as Injury_Engine_Torture
EndFunction

Injury_Engine_Main Function GetMain() global
    return Game.GetFormFromFile(0x800, "Injury_Engine.esp") as Injury_Engine_Main
EndFunction

Faction Function TorturerFaction()
    return Game.GetFormFromFile(FORM_TORTURER_FACTION, "Injury_Engine.esp") as Faction
EndFunction

Faction Function TorturedFaction()
    return Game.GetFormFromFile(FORM_TORTURED_FACTION, "Injury_Engine.esp") as Faction
EndFunction

Package Function HoldPackage()
    return Game.GetFormFromFile(FORM_HOLD_PACKAGE, "Injury_Engine.esp") as Package
EndFunction

Package Function StillPackage()
    return Game.GetFormFromFile(FORM_STILL_PACKAGE, "Injury_Engine.esp") as Package
EndFunction

Injury_Engine_TortureSlot Function Slot(Int i)
    return GetAlias(i) as Injury_Engine_TortureSlot
EndFunction

; Slot index whose torturer is a, or -1.
Int Function SlotOf(Actor a)
    if a == None
        return -1
    endif
    int i = 0
    while i < SLOT_COUNT
        Injury_Engine_TortureSlot s = Slot(i)
        if s != None && s.active && s.GetActorReference() == a
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

; Slot index whose victim is a, or -1.
Int Function SlotOfVictim(Actor a)
    if a == None
        return -1
    endif
    int i = 0
    while i < SLOT_COUNT
        Injury_Engine_TortureSlot s = Slot(i)
        if s != None && s.active && s.victim == a
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

; Slot index of the running torture nearest to a (torturer distance), or -1 when none runs.
Int Function NearestSlot(Actor a)
    int best = -1
    Float bestDistance = 0.0
    int i = 0
    while i < SLOT_COUNT
        Injury_Engine_TortureSlot s = Slot(i)
        if s != None && s.active && s.GetActorReference() != None
            Float d = 0.0
            if a != None
                d = a.GetDistance(s.GetActorReference())
            endif
            if best < 0 || d < bestDistance
                best = i
                bestDistance = d
            endif
        endif
        i += 1
    endwhile
    return best
EndFunction

Int Function FreeSlot()
    int i = 0
    while i < SLOT_COUNT
        Injury_Engine_TortureSlot s = Slot(i)
        if s != None && !s.active && !s.finishing
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

Bool Function IsTorturing(Actor a)
    return SlotOf(a) >= 0
EndFunction

Bool Function IsTortured(Actor a)
    return SlotOfVictim(a) >= 0
EndFunction

; Starts (or restarts with a new method / victim) torturer's torture. source = injury source id; maxSwings > 0: a short
; torture (YAML hits "few") that ends after that many strikes, 0: until stopped. False if refused.
Bool Function StartTorture(Actor initiator, Actor torturer, Actor victim, String source, Int maxSwings = 0)
    if !IsRunning()
        Start()
    endif
    int i = SlotOf(torturer)
    if i >= 0
        Slot(i).Finish("restart")
    else
        i = FreeSlot()
    endif
    if i < 0
        Trace("StartTorture", "every torture slot is busy; " + torturer.GetDisplayName() + " can't start", true)
        return False
    endif
    return Slot(i).Begin(initiator, torturer, victim, source, maxSwings)
EndFunction

; Ends torturer's torture. False when it was not torturing.
Bool Function StopTorture(Actor torturer, String reason)
    int i = SlotOf(torturer)
    if i < 0
        return False
    endif
    Slot(i).Finish(reason)
    return True
EndFunction

; From Actions.Setup on every load: a slot whose actors are gone ends.
Function Validate()
    if !IsRunning()
        Start()
    endif
    int i = 0
    while i < SLOT_COUNT
        Injury_Engine_TortureSlot s = Slot(i)
        if s != None
            s.Validate()
        endif
        i += 1
    endwhile
EndFunction
