--------------------------- MODULE SavedReports ---------------------------
EXTENDS Naturals, Sequences, FiniteSets
CONSTANT Capacity

\* Three known deep links, two slots and one unknown ID. Each edit attempts
\* to persist the entire current list. Reload can read the last good write.
\* Abstract DOM ownership and availability by a live flag at dispatch.
\* Excludes storage parsing, concurrent writers, focus and scroll geometry.
Reports == {"kit", "web", "native"}
Targets == Reports \cup {"unknown"}
Ids(s) == {s[i] : i \in DOMAIN s}
WellFormed(s) ==
    /\ Ids(s) \subseteq Reports
    /\ Cardinality(Ids(s)) = Len(s)
    /\ Len(s) <= Capacity

\* Alternate a bit on every dispatch so even a lost edit (a no-op)
\* is observable to the temporal action property.
VARIABLES saved, stored, visible, current, tick
page == <<saved, stored, visible, current>>
vars == <<page, tick>>

Init ==
    /\ tick = FALSE
    /\ saved = <<>> /\ stored = <<>>
    /\ visible = FALSE /\ current \in Reports

Show ==
    /\ saved # <<>> /\ visible' = TRUE
    /\ UNCHANGED <<saved, stored, current>>

Dismiss ==
    /\ visible' = FALSE
    /\ UNCHANGED <<saved, stored, current>>

Reload ==
    /\ saved' = stored /\ visible' = FALSE
    /\ UNCHANGED <<stored, current>>

\* The pin button operates on the current report, independently of the
\* menu. A direct removal or jump requires a live, visible saved row.
Member(t, live) == live /\ visible /\ t \in Reports /\ t \in Ids(saved)

Edit(t, add, ok) ==
    /\ saved' = IF add THEN Append(saved, t)
                ELSE SelectSeq(saved, LAMBDA id : id # t)
    /\ stored' = IF ok THEN saved' ELSE stored
    /\ visible' = (visible /\ saved' # <<>>)
    /\ UNCHANGED current

Pin(ok) ==
    IF current \in Ids(saved) THEN Edit(current, FALSE, ok)
    ELSE IF Len(saved) < Capacity THEN Edit(current, TRUE, ok)
    ELSE UNCHANGED page

Remove(t, live, ok) ==
    IF Member(t, live) THEN Edit(t, FALSE, ok) ELSE UNCHANGED page

Jump(t, live) ==
    IF Member(t, live)
    THEN /\ current' = t /\ visible' = FALSE /\ UNCHANGED <<saved, stored>>
    ELSE UNCHANGED page

\* Ordinary topic navigation need not start from a saved report.
Visit(t) ==
    /\ current' = t /\ visible' = FALSE
    /\ UNCHANGED <<saved, stored>>

Dispatch ==
    \/ Show \/ Dismiss \/ Reload
    \/ \E t \in Reports : Visit(t)
    \/ \E ok \in BOOLEAN : Pin(ok)
    \/ \E t \in Targets, live \in BOOLEAN :
          Jump(t, live) \/ (\E ok \in BOOLEAN : Remove(t, live, ok))

Next == Dispatch /\ tick' = ~tick

Valid ==
    /\ WellFormed(saved) /\ WellFormed(stored)
    /\ visible => saved # <<>>
    /\ current \in Reports

\* Reference removal by splitting around the original position.
Without(t) ==
    LET i == CHOOSE j \in DOMAIN saved : saved[j] = t
    IN SubSeq(saved, 1, i-1) \o SubSeq(saved, i+1, Len(saved))

Committed(s, ok) ==
    /\ saved' = s /\ UNCHANGED current
    /\ IF ok THEN stored' = s ELSE UNCHANGED stored

Check ==
    /\ Dismiss => (~visible' /\ UNCHANGED <<current, saved, stored>>)
    /\ Reload => (saved' = stored /\ ~visible' /\ UNCHANGED stored)
    /\ \A ok \in BOOLEAN : Pin(ok) =>
          IF current \in Ids(saved) THEN Committed(Without(current), ok)
          ELSE IF Len(saved) = Capacity THEN UNCHANGED page
          ELSE Committed(saved \o <<current>>, ok)
    /\ \A t \in Targets, live \in BOOLEAN :
          LET allowed == visible /\ live /\ (\E i \in DOMAIN saved : saved[i] = t)
          IN /\ Jump(t, live) =>
                   IF allowed THEN current' = t /\ ~visible' /\ UNCHANGED <<saved, stored>>
                   ELSE UNCHANGED page
             /\ \A ok \in BOOLEAN : Remove(t, live, ok) =>
                   IF allowed THEN Committed(Without(t), ok) ELSE UNCHANGED page

Behavior == [][Check]_vars
=============================================================================
