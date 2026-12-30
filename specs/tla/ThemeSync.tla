----------------------------- MODULE ThemeSync -----------------------------
EXTENDS Naturals, Sequences

\* One observing page and an external writer. Two queued notifications
\* suffice for a stale payload. Writes while cached can go unreported.
\* Persistent storage is readable and session fallback writes succeed.
Themes == {"dark", "light"}
Values == Themes \cup {"missing", "invalid"}
Events == Values \cup {"clear"}
Read(value) == IF value \in Themes THEN value ELSE "dark"

VARIABLES stored, shown, pending, cached, fallback
temporary == fallback[1]
baseline == fallback[2]
vars == <<stored, shown, pending, cached, fallback>>

\* Compare raw stored values, including missing, before applying defaults.
NoFallback == <<"missing", "none">>
Matches == temporary \in Themes /\ baseline = stored
Effective == IF Matches THEN temporary ELSE Read(stored)

Init ==
    /\ fallback = NoFallback
    /\ stored \in Values
    /\ shown = Read(stored)
    /\ pending = <<>>
    /\ cached = FALSE

External(event) ==
    /\ cached \/ Len(pending) < 2
    /\ stored' = IF event = "clear" THEN "missing" ELSE event
    /\ pending' = IF cached THEN pending ELSE Append(pending, event)
    /\ UNCHANGED <<shown, cached, fallback>>

Toggle ==
    /\ ~cached
    /\ shown' = IF shown = "light" THEN "dark" ELSE "light"
    /\ \/ /\ stored' = shown'
          /\ fallback' = NoFallback
       \/ /\ UNCHANGED stored
          /\ fallback' = <<shown', stored>>
    /\ UNCHANGED <<pending, cached>>

Restore ==
    /\ shown' = Effective
    /\ fallback' = IF Matches THEN fallback ELSE NoFallback

Deliver ==
    /\ ~cached
    /\ pending # <<>>
    /\ pending' = Tail(pending)
    /\ Restore
    /\ UNCHANGED <<stored, cached>>

PageTransition ==
    /\ cached' = ~cached
    /\ IF cached THEN Restore ELSE UNCHANGED <<shown, fallback>>
    /\ UNCHANGED <<stored, pending>>

Next == (\E event \in Events : External(event)) \/ Toggle \/ Deliver \/ PageTransition

TypeOK ==
    /\ fallback \in (Themes \X Values) \cup {NoFallback}
    /\ stored \in Values
    /\ shown \in Themes
    /\ pending \in UNION {[1..n -> Events] : n \in 0..2}
    /\ cached \in BOOLEAN

NoStaleFallback == fallback = NoFallback \/ baseline = stored
Settled == (~cached /\ pending = <<>>) => (shown = Effective /\ NoStaleFallback)

\* Check the pre-refresh choice even with other events pending. Checking
\* only the final state would miss premature deletion of a valid fallback.
Refresh ==
    [][ (Len(pending') < Len(pending) \/ (cached /\ ~cached')) =>
        (/\ UNCHANGED stored
         /\ NoStaleFallback'
         /\ IF baseline = stored
               THEN shown' = temporary /\ UNCHANGED fallback
               ELSE shown' = Read(stored) /\ fallback' = NoFallback) ]_vars
=============================================================================
