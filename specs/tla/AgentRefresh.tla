--------------------------- MODULE AgentRefresh ---------------------------
\* Two mounted controls with one observed Boolean each. Records for the
\* same target coalesce because delivery reads its current state. A mutation
\* can run between visits or after the last visit before refresh returns.
Controls == {"a", "b"}
VARIABLES live, published, queued, phase, remaining
vars == <<live, published, queued, phase, remaining>>

Init ==
    /\ live = [c \in Controls |-> FALSE]
    /\ published = live
    /\ queued = {}
    /\ phase = "idle"
    /\ remaining = {}

Mutate(c) ==
    /\ live' = [live EXCEPT ![c] = ~@]
    /\ queued' = queued \cup {c}
    /\ UNCHANGED <<published, phase, remaining>>

\* Expand an observed fieldset toggle into the affected descendants.
\* Here both controls inherit disabled and neither has a local override.
GroupToggle ==
    /\ live' = [c \in Controls |-> ~live[c]]
    /\ queued' = Controls
    /\ UNCHANGED <<published, phase, remaining>>

Start(scope) ==
    /\ phase = "idle"
    /\ remaining' = scope
    /\ phase' = IF scope = Controls THEN "full" ELSE "partial"
    \* Only a complete visit covers every target in takeRecords().
    /\ queued' = IF scope = Controls THEN {} ELSE queued
    /\ UNCHANGED <<live, published>>

Visit(c) ==
    /\ c \in remaining
    /\ published' = [published EXCEPT ![c] = live[c]]
    /\ remaining' = remaining \ {c}
    /\ UNCHANGED <<live, queued, phase>>

Finish ==
    /\ phase # "idle" /\ remaining = {}
    /\ phase' = "idle"
    /\ UNCHANGED <<live, published, queued, remaining>>

\* One observer batch, outside the synchronous refresh stack.
Deliver ==
    /\ phase = "idle" /\ queued # {}
    /\ published' = [c \in Controls |-> IF c \in queued THEN live[c] ELSE published[c]]
    /\ queued' = {}
    /\ UNCHANGED <<live, phase, remaining>>

Next ==
    \/ \E c \in Controls : Mutate(c) \/ Visit(c) \/ Start({c})
    \/ GroupToggle
    \/ Start(Controls) \/ Finish \/ Deliver

Covered == \A c \in Controls : published[c] # live[c] => c \in queued \cup remaining

\* Check retention even if a later visit or second toggle hides the change.
RecordOrder == [][
    /\ (phase = "idle" /\ phase' = "full") => queued' = {}
    /\ (phase = "idle" /\ phase' = "partial") => queued' = queued
    /\ phase # "idle" => queued \subseteq queued'
    /\ \A c \in Controls : live'[c] # live[c] => c \in queued'
]_vars
=============================================================================
