-------------------------- MODULE RatingDelivery --------------------------
EXTENDS Naturals

\* One intact, enabled group. Rating.tla covers disabled targets, native
\* form resets and disposal. Here each dispatch state is observable after
\* capture and before the target handler. Checked bits and group index
\* follow the DOM, while the displayed rating commits on change.
Stars == 1..5
Dispatch == {"click", "input", "change"}
VARIABLES phase, native, value, checked, index, pending
vars == <<phase, native, value, checked, index, pending>>

Init ==
    /\ phase = "idle" /\ native \in Stars /\ value = native
    /\ checked = {native} /\ index = native - 1 /\ pending = FALSE

\* Radio preactivation is provisional until click is accepted.
\* Also allow keyboard delivery starting directly with input.
Begin(i, first) ==
    /\ phase = "idle" /\ phase' = first /\ native' = i
    /\ UNCHANGED <<value, checked, index, pending>>

\* Use the last published index, which may differ from the committed
\* value after a veto. Repeated capture of the same choice needs no writes.
Mirror ==
    IF index + 1 = native THEN UNCHANGED <<index, checked>>
    ELSE /\ checked' = (checked \ {index + 1}) \cup {native}
         /\ index' = native - 1

Capture ==
    /\ phase \in {"beforeClick", "beforeInput", "input"}
    /\ phase' = CASE phase = "beforeClick" -> "click"
                 [] phase = "beforeInput" -> "input"
                 [] OTHER -> "change"
    /\ Mirror
    /\ UNCHANGED <<native, value, pending>>

Accept ==
    /\ phase = "click"
    /\ phase' = IF native = value THEN "idle" ELSE "beforeInput"
    /\ UNCHANGED <<native, value, checked, index, pending>>

\* The browser restores the earlier radio after click dispatch. No input
\* or change follows. Another selection can precede the repair task.
Veto ==
    /\ phase = "click" /\ phase' = "idle" /\ native' = value
    /\ pending' = TRUE /\ UNCHANGED <<value, checked, index>>

Commit ==
    /\ phase = "change" /\ phase' = "idle" /\ value' = native
    /\ UNCHANGED <<native, checked, index, pending>>

\* Multiple canceled clicks can share a repair: always sample the current
\* selection, never the one stored when the callback was scheduled.
Repair ==
    /\ phase = "idle" /\ pending /\ pending' = FALSE
    /\ checked' = {native} /\ index' = native - 1
    /\ UNCHANGED <<phase, native, value>>

Next == Capture \/ Accept \/ Veto \/ Commit \/ Repair
        \/ (\E i \in Stars, first \in {"beforeClick", "beforeInput"} : Begin(i, first))

\* A queued task eventually runs between dispatches even if new edits
\* keep arriving. Capture and target handlers always finish.
Spec == Init /\ [][Next]_vars /\ WF_vars(Next) /\ SF_vars(Repair)

Coherent == checked = {native} /\ index = native - 1
Consistent ==
    /\ native \in Stars /\ value \in Stars
    /\ checked = {index + 1} /\ index \in 0..4
    /\ (phase \in Dispatch => Coherent)
    /\ (phase = "idle" => native = value)
    /\ (phase = "idle" /\ ~pending => Coherent)

Delivery ==
    /\ (phase = "click" /\ phase' = "idle" /\ native # value =>
        native' = value /\ pending' /\ UNCHANGED value)
    /\ (phase = "change" => value' = native)
    /\ (phase # "change" => UNCHANGED value)
    /\ (pending /\ ~pending' => Coherent' /\ UNCHANGED <<native, value>>)

DispatchSafety == [][Delivery]_vars
Repaired == pending ~> ~pending
=============================================================================
