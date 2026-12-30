------------------------------- MODULE Rating -------------------------------
EXTENDS Naturals

\* A mounted group moves as a unit between two forms. A selection samples
\* the target's disabled state at dispatch. Zero denotes a stale ID or
\* no onChange call. A nonzero notice models one call with that value.
Stars == 1..5
Forms == {"A", "B"}
VARIABLES initial, owner, live, checked, shown, pending, queued, event, notice
vars == <<initial, owner, live, checked, shown, pending, queued, event, notice>>

Init ==
    /\ initial \in Stars /\ owner = "A" /\ live = TRUE
    /\ checked = {initial} /\ shown = initial
    /\ pending = FALSE /\ queued = FALSE
    /\ event = <<"init">> /\ notice = 0

\* Once native defaults have been restored, compare against the starting
\* value even when the user edits before the deferred publication.
Effective == IF pending THEN initial ELSE shown

Select(i, disabled) ==
    /\ event' = <<"select", i, disabled>>
    /\ UNCHANGED <<initial, owner, live, queued>>
    /\ IF live /\ i \in Stars /\ ~disabled
       THEN /\ checked' = {i} /\ shown' = i /\ pending' = FALSE
            /\ notice' = IF i = Effective THEN 0 ELSE i
       ELSE /\ UNCHANGED <<checked, shown, pending>>
            /\ notice' = 0

\* One step ends native reset dispatch. A veto does not invalidate a
\* previous accepted reset. Deferred handlers drain the latest work.
Reset(form, veto) ==
    LET accepted == form = owner /\ ~veto
    IN /\ live /\ event' = <<"reset", form, veto>> /\ notice' = 0
       /\ checked' = IF accepted THEN {initial} ELSE checked
       /\ pending' = (pending \/ accepted)
       /\ queued' = (queued \/ form = owner)
       /\ UNCHANGED <<initial, owner, live, shown>>

Deliver ==
    /\ queued /\ event' = <<"timer">> /\ notice' = 0
    /\ shown' = IF live THEN Effective ELSE shown
    /\ pending' = FALSE /\ queued' = FALSE
    /\ UNCHANGED <<initial, owner, live, checked>>

Move ==
    /\ live /\ event' = <<"move">> /\ notice' = 0
    /\ owner' = IF owner = "A" THEN "B" ELSE "A"
    /\ UNCHANGED <<initial, live, checked, shown, pending, queued>>

Dispose ==
    /\ live /\ event' = <<"dispose">> /\ notice' = 0
    /\ live' = FALSE /\ pending' = FALSE
    /\ UNCHANGED <<initial, owner, checked, shown, queued>>

Next == Deliver \/ Move \/ Dispose
        \/ (\E form \in Forms, veto \in BOOLEAN : Reset(form, veto))
        \/ (\E i \in 0..5, disabled \in BOOLEAN : Select(i, disabled))

Spec == Init /\ [][Next]_vars /\ WF_vars(Deliver)

Consistent ==
    /\ shown \in Stars /\ checked \in {{i} : i \in Stars}
    /\ (pending => live /\ queued /\ checked = {initial})
    /\ (live /\ ~pending => checked = {shown})
    /\ (notice # 0 => live /\ notice = shown /\ checked = {notice})

\* Check notifications against the actual pre-event radio, not the
\* potentially stale value displayed by the component.
CheckStep ==
    /\ (~live => UNCHANGED <<checked, shown, live>>)
    /\ IF event'[1] = "select"
       THEN LET i == event'[2]
            IN IF ~live \/ i = 0 \/ event'[3]
               THEN notice' = 0 /\ UNCHANGED checked
               ELSE checked' = {i} /\ shown' = i /\ ~pending'
                    /\ notice' = (IF i \in checked THEN 0 ELSE i)
       ELSE notice' = 0
    /\ (event'[1] = "reset" =>
           IF event'[2] = owner /\ ~event'[3]
           THEN checked' = {initial} /\ pending'
           ELSE UNCHANGED <<checked, pending, shown>>)
    /\ (event'[1] = "timer" /\ live => UNCHANGED checked /\ checked = {shown'})
    /\ (event'[1] = "move" => UNCHANGED <<checked, shown, pending>>)

SelectionSafety == [][CheckStep]_vars
Drains == queued ~> ~queued
=============================================================================
