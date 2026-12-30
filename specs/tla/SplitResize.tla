---------------------------- MODULE SplitResize ----------------------------
EXTENDS Naturals

\* One settled event per transition. Abstract the gesture threshold into
\* jitter, vertical pan and horizontal motion. Only the captured pointer's
\* events are modeled. Mouse down starts a drag immediately.
Default == 44
Clamp(n) == IF n < 30 THEN 30 ELSE IF n > 60 THEN 60 ELSE n
Keys == {"left", "right", "home", "end"}
Stops == Keys \cup {"cancel", "resize", "reset", "destroy", "release"}
Events == Stops \cup {"down", "touch", "jitter", "pan", "horizontal"}

VARIABLES enabled, rtl, wide, live, visible, phase, aside, published, last
vars == <<enabled, rtl, wide, live, visible, phase, aside, published, last>>

Init ==
    /\ enabled \in BOOLEAN /\ rtl \in BOOLEAN /\ wide \in BOOLEAN
    /\ live = TRUE /\ visible = (enabled /\ wide) /\ phase = "idle"
    /\ aside = Default /\ published = Default /\ last = "init"

\* Cancel includes lost capture. Release follows any final position update.
\* Once horizontal intent wins, additional motion uses the drag path.
Gesture(e) ==
    CASE ~visible \/ e \in Stops -> "idle"
      [] OTHER -> CASE phase = "idle" /\ e = "down" -> "drag"
                    [] phase = "idle" /\ e = "touch" -> "pending"
                    [] phase = "pending" /\ e = "pan" -> "idle"
                    [] phase = "pending" /\ e = "horizontal" -> "drag"
                    [] OTHER -> phase

Step(e) ==
    /\ last' = e
    /\ UNCHANGED <<enabled, rtl>>
    /\ live' = (live /\ e # "destroy")
    /\ wide' = IF live /\ e = "resize" THEN ~wide ELSE wide
    /\ visible' = (enabled /\ live' /\ wide')
    /\ phase' = Gesture(e)
    /\ CASE e = "reset" /\ visible -> aside' = Default
         [] e = "horizontal" /\ phase' = "drag" ->
                \* Rounded target from the left edge, including both clamps.
                \E x \in 29..71 : aside' = Clamp(IF rtl THEN 100 - x ELSE x)
         [] e \in Keys /\ visible ->
                aside' = CASE e = "home" -> 30
                           [] e = "end" -> 60
                           [] (e = "right") # rtl -> Clamp(aside + 1)
                           [] OTHER -> Clamp(aside - 1)
         [] OTHER -> UNCHANGED aside
    /\ published' = aside'

Next == \E e \in Events : Step(e)

Consistent ==
    /\ aside \in 30..60 /\ published = aside
    /\ visible = (live /\ enabled /\ wide)
    /\ phase \in {"idle", "pending", "drag"}
    /\ (phase # "idle" => visible)
    /\ (~enabled => aside = Default)
    /\ (last \in Stops => phase = "idle")
    /\ (last = "reset" /\ visible => aside = Default)

CheckStep ==
    /\ (~live => UNCHANGED <<live, wide, visible, phase, aside, published>>)
    /\ (~visible => UNCHANGED aside)
    /\ (last' \notin (Keys \cup {"horizontal", "reset"}) => UNCHANGED aside)
    /\ (visible /\ last' = "home" => aside' = 30)
    /\ (visible /\ last' = "end" => aside' = 60)
    /\ (visible /\ last' \in {"left", "right"} =>
        IF last' = (IF rtl THEN "left" ELSE "right")
        THEN aside' = (IF aside = 60 THEN 60 ELSE aside + 1)
        ELSE aside' = (IF aside = 30 THEN 30 ELSE aside - 1))

\* A canceled pointer cannot restart by moving, even when a key took
\* ownership without a numerical change at a clamp.
CheckGesture ==
    /\ (phase = "idle" /\ visible /\ last' = "touch" => phase' = "pending")
    /\ (phase = "pending" /\ last' = "jitter" => phase' = "pending")
    /\ (phase = "pending" /\ last' = "pan" => phase' = "idle")
    /\ (phase = "pending" /\ last' = "horizontal" => phase' = "drag")
    /\ (phase = "idle" /\ last' \in {"horizontal", "jitter", "pan"} =>
        UNCHANGED <<phase, aside>>)
    /\ (last' \in Keys => phase' = "idle")

SafeEvents == [][CheckStep]_vars
GestureSafety == [][CheckGesture]_vars
=============================================================================
