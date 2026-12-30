--------------------------- MODULE SavedReports ---------------------------
EXTENDS Naturals, Sequences, FiniteSets
CONSTANT Capacity

\* Three known deep links, two slots and one unknown ID. Until a write fails, edits try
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
VARIABLES saved, stored, visible, current, temporary, tick
page == <<saved, stored, visible, current, temporary>>
vars == <<page, tick>>

Init ==
    /\ tick = FALSE /\ temporary = FALSE
    /\ saved = <<>> /\ stored = <<>>
    /\ visible = FALSE /\ current \in Reports

Show ==
    /\ visible' = TRUE
    /\ UNCHANGED <<saved, stored, current, temporary>>

Dismiss ==
    /\ visible' = FALSE
    /\ UNCHANGED <<saved, stored, current, temporary>>

Reload ==
    /\ saved' = stored /\ visible' = FALSE /\ temporary' = FALSE
    /\ UNCHANGED <<stored, current>>

\* The selection button is active inside an open panel. A direct removal
\* or jump additionally requires a live saved row.
Member(t, live) == live /\ visible /\ t \in Reports /\ t \in Ids(saved)

Edit(t, add, ok) ==
    /\ saved' = IF add THEN Append(saved, t)
                ELSE SelectSeq(saved, LAMBDA id : id # t)
    /\ temporary' = (temporary \/ ~ok)
    /\ stored' = IF temporary' THEN stored ELSE saved'
    /\ UNCHANGED visible
    /\ UNCHANGED current

Pin(ok) ==
    IF ~visible THEN UNCHANGED page
    ELSE IF current \in Ids(saved) THEN Edit(current, FALSE, ok)
    ELSE IF Len(saved) < Capacity THEN Edit(current, TRUE, ok)
    ELSE UNCHANGED page

Remove(t, live, ok) ==
    IF Member(t, live) THEN Edit(t, FALSE, ok) ELSE UNCHANGED page

Jump(t, live) ==
    IF Member(t, live)
    THEN /\ current' = t /\ visible' = FALSE /\ UNCHANGED <<saved, stored, temporary>>
    ELSE UNCHANGED page

\* Ordinary topic navigation need not start from a saved report.
Visit(t) ==
    /\ current' = t /\ visible' = FALSE
    /\ UNCHANGED <<saved, stored, temporary>>

Dispatch ==
    \/ Show \/ Dismiss \/ Reload
    \/ \E t \in Reports : Visit(t)
    \/ \E ok \in BOOLEAN : Pin(ok)
    \/ \E t \in Targets, live \in BOOLEAN :
          Jump(t, live) \/ (\E ok \in BOOLEAN : Remove(t, live, ok))

Next == Dispatch /\ tick' = ~tick

Valid ==
    /\ WellFormed(saved) /\ WellFormed(stored)
    /\ (temporary \/ saved = stored)
    /\ current \in Reports

\* Reference removal by splitting around the original position.
Without(t) ==
    LET i == CHOOSE j \in DOMAIN saved : saved[j] = t
    IN SubSeq(saved, 1, i-1) \o SubSeq(saved, i+1, Len(saved))

Committed(s, ok) ==
    /\ saved' = s /\ UNCHANGED current
    /\ IF temporary \/ ~ok THEN temporary' /\ UNCHANGED stored ELSE ~temporary' /\ stored' = s

Check ==
    /\ Dismiss => (~visible' /\ UNCHANGED <<current, saved, stored>>)
    /\ Reload => (saved' = stored /\ ~visible' /\ UNCHANGED stored)
    /\ \A ok \in BOOLEAN : Pin(ok) =>
          IF ~visible THEN UNCHANGED page
          ELSE IF current \in Ids(saved) THEN Committed(Without(current), ok)
          ELSE IF Len(saved) = Capacity THEN UNCHANGED page
          ELSE Committed(saved \o <<current>>, ok)
    /\ \A t \in Targets, live \in BOOLEAN :
          LET allowed == visible /\ live /\ (\E i \in DOMAIN saved : saved[i] = t)
          IN /\ Jump(t, live) =>
                   IF allowed THEN current' = t /\ ~visible' /\ UNCHANGED <<saved, stored, temporary>>
                   ELSE UNCHANGED page
             /\ \A ok \in BOOLEAN : Remove(t, live, ok) =>
                   IF allowed THEN Committed(Without(t), ok) ELSE UNCHANGED page

Behavior == [][Check]_vars
=============================================================================
