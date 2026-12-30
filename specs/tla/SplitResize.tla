---------------------------- MODULE SplitResize ----------------------------
EXTENDS Naturals

\* One settled event per transition. Pointer coordinates are rounded
\* percentages from the left edge. Include both sides of each clamp.
Default == 44
Clamp(n) == IF n < 30 THEN 30 ELSE IF n > 60 THEN 60 ELSE n
Keys == {"left", "right", "home", "end"}
Events == Keys \cup {"down", "move", "cancel", "resize", "reset", "destroy"}

VARIABLES enabled, rtl, wide, live, visible, dragging, aside, published, last
vars == <<enabled, rtl, wide, live, visible, dragging, aside, published, last>>

Init ==
    /\ enabled \in BOOLEAN /\ rtl \in BOOLEAN /\ wide \in BOOLEAN
    /\ live = TRUE /\ visible = (enabled /\ wide) /\ dragging = FALSE
    /\ aside = Default /\ published = Default /\ last = "init"

\* "cancel" also covers pointer release and lost capture.
\* Only a visible separator accepts a reset or keyboard adjustment.
Step(e) ==
    /\ last' = e
    /\ UNCHANGED <<enabled, rtl>>
    /\ live' = (live /\ e # "destroy")
    /\ wide' = IF live /\ e = "resize" THEN ~wide ELSE wide
    /\ visible' = (enabled /\ live' /\ wide')
    /\ dragging' = (visible' /\ e \notin (Keys \cup {"cancel", "reset"}) /\ (dragging \/ e = "down"))
    /\ CASE e = "reset" /\ visible -> aside' = Default
         [] e = "move" /\ dragging ->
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
    /\ (dragging => visible)
    /\ (~enabled => aside = Default)
    /\ (last \in (Keys \cup {"cancel", "resize", "reset", "destroy"}) => ~dragging)
    /\ (last = "reset" /\ visible => aside = Default)

CheckStep ==
    /\ (~live => UNCHANGED <<live, wide, visible, dragging, aside, published>>)
    /\ (last' = "move" /\ ~dragging => UNCHANGED aside)
    /\ (last' \in (Keys \cup {"reset"}) /\ ~visible => UNCHANGED aside)
    /\ (last' \in {"resize", "cancel", "down", "destroy"} => UNCHANGED aside)
    /\ (visible /\ last' = "home" => aside' = 30)
    /\ (visible /\ last' = "end" => aside' = 60)
    /\ (visible /\ last' \in {"left", "right"} =>
        IF last' = (IF rtl THEN "left" ELSE "right")
        THEN aside' = (IF aside = 60 THEN 60 ELSE aside + 1)
        ELSE aside' = (IF aside = 30 THEN 30 ELSE aside - 1))

SafeEvents == [][CheckStep]_vars
=============================================================================
