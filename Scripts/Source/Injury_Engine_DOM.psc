Scriptname Injury_Engine_DOM Hidden
; Diary of Mine calls. Every DOM type is referenced only here, so this script loads only when a caller has checked
; that DiaryOfMine.esm is loaded. Compiled against the stubs in Headers_Source/DOM (never shipped).

; Gives a Diary of Mine slave DOM's "Hold weapons" permission, the way DOM's own MCM toggle does
; (DOM_Mind.should_hold_weapons = true: faction DOMShouldHoldWeapons plus DOM's cached flag, which its
; OnObjectEquipped reads; the faction alone would leave DOM stripping the whip). True when DOM took it.
Bool Function AllowWeapons(Actor a) global
    return SetWeapons(a, True)
EndFunction

; Takes the permission back (DOM's MCM toggle off): DOM moves the slave's weapons to its inventory bag.
Bool Function ForbidWeapons(Actor a) global
    return SetWeapons(a, False)
EndFunction

; DOM_Mind.should_hold_weapons = allow. True when DOM took it.
Bool Function SetWeapons(Actor a, Bool allow) global
    if a == None || Game.GetModByName("DiaryOfMine.esm") == 255
        return False
    endif
    DOM_API api = Game.GetFormFromFile(0xD61, "DiaryOfMine.esm") as DOM_API
    if api == None
        Debug.Trace("[Injury_Engine_DOM] SetWeapons: DOM_API not found")
        return False
    endif
    DOM_Actor slave = api.GetDOMActor(a)
    if slave == None || slave.mind == None
        Debug.Trace("[Injury_Engine_DOM] SetWeapons: no DOM actor for " + a.GetDisplayName())
        return False
    endif
    slave.mind.should_hold_weapons = allow
    Debug.Trace("[Injury_Engine_DOM] SetWeapons: " + a.GetDisplayName() + " may hold weapons: " + allow)
    return True
EndFunction
