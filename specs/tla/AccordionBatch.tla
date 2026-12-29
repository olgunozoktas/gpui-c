-------------------------- MODULE AccordionBatch --------------------------
EXTENDS Naturals, Sequences, FiniteSets

\* One scene 107 instance. Zero represents an invalid target or outside focus.
\* Disabled, inert and stale controls are absent from enabled. All inputs
\* are fixed during validation. The first focus callback sees the commit.
Headers == {1020, 1021}
Targets == Headers \cup {0}
Batches == UNION {[1..n -> Targets] : n \in 0..4}

VARIABLES enabled, batch, expanded, focus, phase
vars == <<enabled, batch, expanded, focus, phase>>

Init ==
    /\ enabled \in SUBSET Headers
    /\ batch \in Batches
    /\ expanded \in SUBSET Headers
    /\ focus \in Targets
    /\ phase = "ready"

Odd(h) == Cardinality({i \in DOMAIN batch : batch[i] = h}) % 2 = 1

Dispatch ==
    /\ phase = "ready"
    /\ UNCHANGED <<enabled, batch>>
    /\ IF Len(batch) > 0 /\ (\A i \in DOMAIN batch : batch[i] \in enabled)
       THEN /\ expanded' = {h \in Headers : (h \in expanded) # Odd(h)}
            /\ focus' = batch[Len(batch)]
            /\ phase' = "committed"
       ELSE /\ UNCHANGED <<expanded, focus>>
            /\ phase' = "rejected"

Redirect ==
    /\ phase = "committed"
    /\ focus' \in (enabled \cup {0}) \ {focus}
    /\ phase' = "redirected"
    /\ UNCHANGED <<expanded, enabled, batch>>

Next == Dispatch \/ Redirect \/ (phase # "ready" /\ UNCHANGED vars)

\* Independent scalar oracle. A bad suffix rejects even a valid prefix.
RECURSIVE Replay(_, _, _)
Replay(rest, open, active) ==
    IF rest = <<>> THEN [valid |-> TRUE, visible |-> open, target |-> active]
    ELSE LET h == Head(rest)
             toggled == IF h \in open THEN open \ {h} ELSE open \cup {h}
         IN IF h \notin enabled THEN [valid |-> FALSE]
            ELSE Replay(Tail(rest), toggled, h)

AtomicBatch ==
    [][ (phase = "ready" /\ phase' # "ready") =>
        LET result == Replay(batch, expanded, focus)
        IN IF batch = <<>> \/ ~result.valid
           THEN phase' = "rejected" /\ UNCHANGED <<expanded, focus>>
           ELSE /\ phase' = "committed"
                /\ expanded' = result.visible
                /\ focus' = result.target
      ]_vars

RespectRedirect ==
    [][ /\ (phase = "committed" => UNCHANGED expanded)
        /\ (phase = "redirected" => UNCHANGED <<expanded, focus>>)
      ]_vars
=============================================================================
