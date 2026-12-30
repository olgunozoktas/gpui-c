--------------------------- MODULE RangeGesture ---------------------------
EXTENDS Naturals

\* Five rounded rail positions in logical order after direction mapping.
\* Only the owning pointer is modeled. Touch intent is classified externally.
Positions == 0..4
Keys == {"keyLow", "keyHigh"}
Events == {"touch", "move", "tap", "jitter", "pan", "cancel"} \cup Keys
VARIABLES low, high, phase, origin, event, target
vars == <<low, high, phase, origin, event, target>>

Init ==
    /\ low \in Positions /\ high \in low..4
    /\ phase = "idle" /\ origin = 0
    /\ event = "init" /\ target = 0

\* Delay thumb selection at an exact overlap until a direction is known.
Pick(x) ==
    IF low = high /\ x = low THEN "undecided"
    ELSE IF 2 * x <= low + high THEN "lower" ELSE "upper"

Apply(thumb, x) ==
    /\ low' = IF thumb = "lower" THEN (IF x > high THEN high ELSE x) ELSE low
    /\ high' = IF thumb = "upper" THEN (IF x < low THEN low ELSE x) ELSE high

\* A tap releases at the starting position. An active drag ends with a
\* final move, then cancel (also models pointercancel or lost capture).
Step(e, x) ==
    /\ event' = e /\ target' = x
    /\ CASE e = "touch" /\ phase = "idle" ->
                /\ phase' = "pending" /\ UNCHANGED <<low, high>>
         [] e = "tap" /\ phase = "pending" ->
                /\ phase' = "idle" /\ Apply(Pick(origin), origin)
         [] e = "move" /\ phase # "idle" ->
                LET first == IF phase = "pending" THEN Pick(origin) ELSE phase
                IN /\ phase' = IF first = "undecided" THEN Pick(x) ELSE first
                   /\ Apply(phase', x)
         [] e = "cancel" \/ (e = "pan" /\ phase = "pending") ->
                /\ phase' = "idle" /\ UNCHANGED <<low, high>>
         [] e \in Keys ->
                /\ phase' = "idle"
                /\ Apply(IF e = "keyLow" THEN "lower" ELSE "upper", x)
         [] OTHER -> UNCHANGED <<phase, low, high>>
    /\ origin' = IF phase' # "pending" THEN 0 ELSE IF phase = "pending" THEN origin ELSE x

Next == \E e \in Events : \E x \in (IF e \in Keys \cup {"touch", "move"} THEN Positions ELSE {0}) :
    Step(e, x)

Ordered ==
    /\ low \in Positions /\ high \in low..4
    /\ phase \in {"idle", "pending", "undecided", "lower", "upper"}
    /\ (phase = "undecided" => low = high)
    /\ (event = "pan" => phase # "pending")
    /\ (event \in Keys \cup {"cancel"} => phase = "idle")

Intent ==
    /\ (event' \in {"touch", "jitter", "pan", "cancel"} => UNCHANGED <<low, high>>)
    /\ (phase = "idle" /\ event' = "touch" => phase' = "pending")
    /\ (phase = "pending" /\ event' = "pan" => phase' = "idle")
    /\ (phase = "pending" /\ event' = "jitter" => UNCHANGED <<phase, origin>>)
    /\ (phase = "pending" /\ event' = "tap" =>
           /\ phase' = "idle"
           /\ IF 2 * origin <= low + high
              THEN low' = origin /\ high' = high
              ELSE low' = low /\ high' = origin)
    /\ (phase = "idle" /\ event' \in {"tap", "move"} => UNCHANGED <<phase, low, high>>)

Thumb ==
    /\ (event' = "move" /\ phase = "pending" /\ ~(low = high /\ origin = low) =>
           phase' = (IF 2 * origin <= low + high THEN "lower" ELSE "upper"))
    /\ (event' = "move" /\ low = high /\
        (phase = "undecided" \/ (phase = "pending" /\ origin = low)) =>
          CASE target' < low -> phase' = "lower" /\ low' = target' /\ high' = high
            [] target' > high -> phase' = "upper" /\ high' = target' /\ low' = low
            [] OTHER -> phase' = "undecided" /\ UNCHANGED <<low, high>>)
    /\ (event' = "move" /\ phase \in {"lower", "upper"} => phase' = phase)
    /\ (event' = "keyLow" \/ (event' = "move" /\ phase' = "lower") =>
           high' = high /\ low' = (IF target' <= high THEN target' ELSE high))
    /\ (event' = "keyHigh" \/ (event' = "move" /\ phase' = "upper") =>
           low' = low /\ high' = (IF target' >= low THEN target' ELSE low))

GestureSafety == [][Intent /\ Thumb]_vars
=============================================================================
