----------------------------- MODULE RangeOwner -----------------------------
EXTENDS Naturals

\* The two thumbs move together between forms or out of a form. Values
\* are five ordered positions, with both defaults away from the limits.
Forms == {"A", "B"}
Positions == 0..4
Default == <<1, 3>>
Intervals == {r \in [1..2 -> Positions] : r[1] <= r[2]}

VARIABLES owner, live, native, shown, pending, queued, last
vars == <<owner, live, native, shown, pending, queued, last>>

Init ==
    /\ owner \in Forms \cup {"none"} /\ live = TRUE
    /\ native = Default /\ shown = Default
    /\ pending = "none" /\ queued = FALSE /\ last = <<"init">>

Move ==
    /\ live /\ owner' \in (Forms \cup {"none"}) \ {owner}
    /\ last' = <<"move">>
    /\ UNCHANGED <<live, native, shown, pending, queued>>

\* Observe reset at the end of dispatch, after any veto. An accepted
\* reset already changed native values. A later canceled reset cannot
\* erase that obligation. Timers coalesce because they drain current work.
Reset(form, canceled) ==
    LET mine == live /\ form = owner
        accepted == mine /\ ~canceled
    IN /\ last' = <<"reset", form, canceled>>
       /\ native' = IF accepted THEN Default ELSE native
       /\ pending' = IF accepted THEN form ELSE pending
       /\ queued' = (queued \/ mine)
       /\ UNCHANGED <<owner, live, shown>>

\* The input handler settles first, then clamps against the restored
\* opposite thumb, consuming the work even if the timer has yet to run.
Settled == IF pending = "none" THEN shown ELSE Default
Edit(thumb, x) ==
    /\ live /\ last' = <<"input", thumb, x>>
    /\ shown' = IF thumb = 1
                THEN <<IF x < Settled[2] THEN x ELSE Settled[2], Settled[2]>>
                ELSE <<Settled[1], IF x > Settled[1] THEN x ELSE Settled[1]>>
    /\ native' = shown' /\ pending' = "none"
    /\ UNCHANGED <<owner, live, queued>>

Deliver ==
    /\ queued /\ queued' = FALSE /\ last' = <<"timer">>
    /\ shown' = IF live THEN Settled ELSE shown
    /\ pending' = "none"
    /\ UNCHANGED <<owner, live, native>>

Dispose ==
    /\ live /\ live' = FALSE /\ owner' = "none"
    /\ pending' = "none" /\ last' = <<"dispose">>
    /\ UNCHANGED <<native, shown, queued>>

Next == Move \/ Dispose \/ Deliver
        \/ (\E f \in Forms, c \in BOOLEAN : Reset(f, c))
        \/ (\E t \in 1..2, x \in Positions : Edit(t, x))

Spec == Init /\ [][Next]_vars /\ WF_vars(Deliver)

Consistent ==
    /\ native \in Intervals /\ shown \in Intervals
    /\ (live /\ pending = "none" => native = shown)
    /\ (pending # "none" => live /\ queued /\ native = Default)
    /\ (~live => owner = "none" /\ pending = "none")

CheckStep ==
    /\ (~live => UNCHANGED <<native, shown, live>>)
    /\ (last'[1] = "move" => UNCHANGED <<pending, native, shown>>)
    /\ (last'[1] = "reset" =>
        IF last'[2] = owner /\ ~last'[3]
        THEN native' = Default /\ pending' = owner /\ UNCHANGED shown
        ELSE UNCHANGED <<native, shown, pending>>)
    /\ (last'[1] = "timer" /\ live => shown' = native /\ pending' = "none")
    /\ (last'[1] = "input" =>
        LET other == 3 - last'[2]
            x == last'[3]
        IN /\ pending' = "none" /\ shown' = native'
           /\ shown'[other] = native[other]
           /\ shown'[last'[2]] = (IF (last'[2] = 1 /\ x > native[2]) \/
                                    (last'[2] = 2 /\ x < native[1])
                                  THEN native[other] ELSE x))

Ownership == [][CheckStep]_vars
Drains == queued ~> ~queued
=============================================================================
