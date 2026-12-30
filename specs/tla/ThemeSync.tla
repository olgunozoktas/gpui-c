----------------------------- MODULE ThemeSync -----------------------------
EXTENDS Naturals, Sequences

\* One observing page and an external writer. Two queued notifications
\* suffice for a stale payload. Writes while cached can go unreported.
Themes == {"dark", "light"}
Values == Themes \cup {"missing", "invalid"}
Events == Values \cup {"clear"}
Read(value) == IF value \in Themes THEN value ELSE "dark"

VARIABLES stored, shown, pending, cached, temporary
vars == <<stored, shown, pending, cached, temporary>>

Effective == IF temporary \in Themes THEN temporary ELSE Read(stored)

Init ==
    /\ temporary = "missing"
    /\ stored \in Values
    /\ shown = Read(stored)
    /\ pending = <<>>
    /\ cached = FALSE

External(event) ==
    /\ cached \/ Len(pending) < 2
    /\ stored' = IF event = "clear" THEN "missing" ELSE event
    /\ pending' = IF cached THEN pending ELSE Append(pending, event)
    /\ UNCHANGED <<shown, cached, temporary>>

Toggle ==
    /\ ~cached
    /\ shown' = IF shown = "light" THEN "dark" ELSE "light"
    /\ \/ /\ stored' = shown'
          /\ temporary' = "missing"
       \/ /\ UNCHANGED stored
          /\ temporary' = shown'
    /\ UNCHANGED <<pending, cached>>

Deliver ==
    /\ ~cached
    /\ pending # <<>>
    /\ pending' = Tail(pending)
    /\ temporary' = "missing"
    /\ shown' = Read(stored)
    /\ UNCHANGED <<stored, cached>>

PageTransition ==
    /\ cached' = ~cached
    /\ shown' = IF cached THEN Effective ELSE shown
    /\ UNCHANGED <<stored, pending, temporary>>

Next == (\E event \in Events : External(event)) \/ Toggle \/ Deliver \/ PageTransition

TypeOK ==
    /\ temporary \in Themes \cup {"missing"}
    /\ stored \in Values
    /\ shown \in Themes
    /\ pending \in UNION {[1..n -> Events] : n \in 0..2}
    /\ cached \in BOOLEAN

Current == (shown = "light") <=> (Effective = "light")
Settled == (~cached /\ pending = <<>>) => Current

\* Check each delivery and persisted pageshow even with more events pending.
Refresh ==
    [][ (Len(pending') < Len(pending) \/ (cached /\ ~cached')) =>
        (Current' /\ UNCHANGED stored) ]_vars
=============================================================================
