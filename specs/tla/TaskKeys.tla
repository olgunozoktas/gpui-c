----------------------------- MODULE TaskKeys -----------------------------
\* One mount. n represents the exact key "local-n" for positive decimal n.
\* Other slugs cannot collide. Parsing, numeric overflow and DOM are omitted.
\* A save atomically scans past live and retired keys, stopping at the bound
\* if no further allocation fits. initial and issued are history for checks.
EXTENDS Naturals, FiniteSets

Keys == 1..5
VARIABLES initial, issued, live, removed, retired, counter
vars == <<initial, issued, live, removed, retired, counter>>

Init ==
    /\ initial \in SUBSET Keys
    /\ issued = {}
    /\ live = initial
    /\ removed = {}
    /\ retired = {}
    /\ counter = 0

Add ==
    \E n \in Keys :
        /\ n > counter
        /\ n \notin live \cup retired
        /\ (counter + 1)..(n - 1) \subseteq live \cup retired
        /\ live' = live \cup {n}
        /\ retired' = retired \ 1..n
        /\ counter' = n
        /\ issued' = issued \cup {n}
        /\ UNCHANGED <<initial, removed>>

Delete ==
    \E n \in live :
        /\ live' = live \ {n}
        /\ removed' = {n}
        /\ retired' = IF n > counter THEN retired \cup {n} ELSE retired
        /\ UNCHANGED <<initial, issued, counter>>

Undo ==
    /\ removed # {}
    /\ live' = live \cup removed
    /\ retired' = retired \ removed
    /\ removed' = {}
    /\ UNCHANGED <<initial, issued, counter>>

Next == Add \/ Delete \/ Undo

Coherent ==
    /\ counter \in 0..5
    /\ issued \subseteq 1..counter
    /\ initial \cap issued = {}
    /\ live \cup removed \subseteq initial \cup issued
    /\ live \cap removed = {}
    /\ Cardinality(removed) <= 1
    /\ retired = (initial \ live) \ 1..counter
    /\ ENABLED Add <=> Keys # initial \cup issued

\* Set union alone would hide duplicate insertions. Check growth and
\* compare the chosen suffix against all keys ever used, even after undo
\* has been overwritten by a later delete.
Fresh ==
    [][ /\ counter' >= counter
        /\ Add =>
             /\ counter' \notin initial \cup issued
             /\ 1..(counter' - 1) \subseteq initial \cup issued
             /\ Cardinality(live') = Cardinality(live) + 1
        /\ Undo =>
             /\ live' = live \cup removed
             /\ Cardinality(live') = Cardinality(live) + 1
      ]_vars
=============================================================================
