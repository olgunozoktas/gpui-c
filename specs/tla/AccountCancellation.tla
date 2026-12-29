--------------------- MODULE AccountCancellation ---------------------
EXTENDS Naturals

\* Three view generations cover login -> recovery -> login. View 0 is
\* destroyed. Each valid submit (including retry) gets a fresh attempt.
Attempts == 1..3
VARIABLES view, owner, ready, sent, aborted, settled, phase, applied
vars == <<view, owner, ready, sent, aborted, settled, phase, applied>>
Outstanding == sent \ settled
Live == {i \in ready \cup Outstanding : owner[i] = view}

Init ==
    /\ view = 1
    /\ owner = [i \in Attempts |-> 0]
    /\ ready = {} /\ sent = {} /\ aborted = {} /\ settled = {}
    /\ phase = "idle" /\ applied = 0

\* Publishing pending state or moving focus can run user code before
\* callback dispatch. Preserve suspended submit handlers across teardown.
Submit(i) ==
    /\ view # 0 /\ phase # "pending" /\ owner[i] = 0
    /\ owner' = [owner EXCEPT ![i] = view]
    /\ ready' = ready \cup {i}
    /\ phase' = "pending" /\ applied' = 0
    /\ UNCHANGED <<view, sent, aborted, settled>>

Resume(i) ==
    /\ ready' = ready \ {i}
    /\ sent' = IF owner[i] = view THEN sent \cup {i} ELSE sent
    /\ UNCHANGED <<view, owner, aborted, settled, phase, applied>>

Remove(nextView) ==
    /\ view # 0
    /\ view' = nextView
    /\ aborted' = aborted \cup {i \in Outstanding : owner[i] = view}
    /\ phase' = "idle" /\ applied' = 0
    /\ UNCHANGED <<owner, ready, sent, settled>>

\* Host promises may resolve or reject even after their signal aborts.
Complete(i) ==
    /\ settled' = settled \cup {i}
    /\ IF owner[i] = view
          THEN /\ phase' \in {"success", "error"} /\ applied' = i
          ELSE UNCHANGED <<phase, applied>>
    /\ UNCHANGED <<view, owner, ready, sent, aborted>>

Next ==
    \/ \E i \in Attempts : Submit(i)
    \/ \E i \in ready : Resume(i)
    \/ view < 3 /\ Remove(view + 1)
    \/ Remove(0)
    \/ \E i \in Outstanding : Complete(i)
    \/ view = 0 /\ ready = {} /\ Outstanding = {} /\ UNCHANGED vars

Pending ==
    /\ (phase = "pending") <=> (Live # {})
    /\ \A i, j \in Live : i = j
Cancellation ==
    /\ aborted \subseteq sent
    /\ \A i \in Outstanding : (i \in aborted) <=> (owner[i] # view)
CurrentResult ==
    /\ (phase \in {"success", "error"}) <=> (applied # 0)
    /\ applied # 0 => (applied \in settled \ aborted /\ owner[applied] = view)
    /\ view = 0 => phase = "idle"
\* Check each transition, including stale completions during a fresh retry.
SafeStep ==
    /\ sent' \ sent \subseteq Live
    /\ aborted' \ aborted \subseteq Outstanding
    /\ (settled' \ settled) \cap aborted # {} => UNCHANGED <<view, phase, applied>>
Safety == [][SafeStep]_vars
=======================================================================
