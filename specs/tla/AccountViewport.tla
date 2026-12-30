------------------------- MODULE AccountViewport -------------------------
\* Native account_event after first paint. Hit tests range over all stable
\* IDs and misses, independently before and after resize. A non-primary
\* button acts like a miss. No pixel geometry or event delivery assumptions.
Layouts == {"stacked", "wide", "tall"}
Controls == {"email", "password", "submit"}
Hits == Controls \cup {"none"}

VARIABLES layout, focus, pressed, origin, event, validated
vars == <<layout, focus, pressed, origin, event, validated>>

Init ==
    /\ layout \in Layouts
    /\ focus = "email"
    /\ pressed = "none"
    /\ origin = "none"
    /\ event = "init"
    /\ validated = FALSE

Down(hit) ==
    /\ event' = "down"
    /\ pressed' = hit
    /\ focus' = IF hit = "none" THEN focus ELSE hit
    /\ origin' = IF hit = "none" THEN "none" ELSE layout
    /\ UNCHANGED <<layout, validated>>

\* Validation toggles a bit so repeated invocations remain observable.
\* It can focus either invalid field or the submit control on success.
Up(hit) ==
    /\ event' = IF hit = "submit" THEN "releaseSubmit" ELSE "releaseOther"
    /\ IF pressed = "submit" /\ hit = "submit"
       THEN /\ validated' = ~validated /\ focus' \in Controls
       ELSE UNCHANGED <<validated, focus>>
    /\ pressed' = "none"
    /\ origin' = "none"
    /\ UNCHANGED layout

\* Include resize within one layout and bursts returning to the original.
Cancel ==
    /\ event' \in {"resize", "cancel"}
    /\ IF event' = "resize" THEN layout' \in Layouts ELSE UNCHANGED layout
    /\ pressed' = "none"
    /\ origin' = "none"
    /\ UNCHANGED <<focus, validated>>

\* With three controls, forward and reverse tab reach both other IDs.
Tab ==
    /\ event' = "tab"
    /\ focus' \in Controls \ {focus}
    /\ UNCHANGED <<layout, pressed, origin, validated>>

Next == Cancel \/ Tab \/ (\E hit \in Hits : Down(hit) \/ Up(hit))

ActivePress ==
    /\ layout \in Layouts /\ focus \in Controls /\ pressed \in Hits
    /\ origin = IF pressed = "none" THEN "none" ELSE layout

SafeStep ==
    /\ event' \in {"resize", "cancel", "releaseSubmit", "releaseOther"}
       => pressed' = "none"
    /\ event' \in {"resize", "cancel"} => UNCHANGED focus
    /\ event' = "down" /\ pressed' # "none" => focus' = pressed'
    /\ (validated' # validated) <=>
       (event' = "releaseSubmit" /\ pressed = "submit" /\ origin = layout)

Safety == [][SafeStep]_vars
=========================================================================
