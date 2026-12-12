Scriptname DOM_Mind extends ReferenceAlias
; Compile-only stub of Diary of Mine's DOM_Mind: only what Injury_Engine_DOM sets. Never shipped.
; The real setter (DOM_Mind.psc) sets faction DOMShouldHoldWeapons and DOM's cached flag, then takes the slave's
; weapons back out of its inventory bag: the same as DOM's MCM "Hold weapons" toggle.

bool Property should_hold_weapons Hidden
    bool Function get()
        return false
    EndFunction
    Function set(bool value)
    EndFunction
EndProperty
