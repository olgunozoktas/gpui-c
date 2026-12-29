----------------------------- MODULE TaskKeys -----------------------------
\* One mount. n represents the exact key "local-n" for positive decimal n.
\* Other slugs cannot collide. Parsing, numeric overflow and DOM are omitted.
\* A save atomically skips indexed, live and retired keys, stopping at the bound
\* if no further allocation fits. initial and issued are history for checks.
EXTENDS Naturals, FiniteSets

Keys == 1..5
VARIABLES limit, bits, initial, issued, live, removed, retired, counter
vars == <<limit, bits, initial, issued, live, removed, retired, counter>>

\* Zero models the fallback-only path. All cuts through the imported
\* prefix are checked independently of the implementation word size.
Reserved == bits \cup live \cup retired

Init ==
    /\ limit = 0
    /\ bits = {}
    /\ initial \in SUBSET Keys
    /\ issued = {}
    /\ live = initial
    /\ removed = {}
    /\ retired = {}
    /\ counter = 0

\* Permit installation at any allocation boundary. The actual skip loop
\* may already have passed occupied suffixes before building the index.
\* Bits behind the cursor no longer matter, including after release.
Install ==
    /\ limit = 0
    /\ limit' \in 1..5
    /\ bits' = (live \cup retired) \cap (1..limit')
    /\ retired' = retired \ (1..limit')
    /\ UNCHANGED <<initial, issued, live, removed, counter>>

Add ==
    \E n \in Keys :
        /\ n > counter
        /\ n \notin Reserved
        /\ (counter + 1)..(n - 1) \subseteq Reserved
        /\ live' = live \cup {n}
        /\ retired' = retired \ 1..n
        /\ counter' = n
        /\ issued' = issued \cup {n}
        /\ UNCHANGED <<limit, bits, initial, removed>>

Delete ==
    \E n \in live :
        /\ live' = live \ {n}
        /\ removed' = {n}
        /\ retired' = IF n > counter /\ n > limit THEN retired \cup {n} ELSE retired
        /\ UNCHANGED <<limit, bits, initial, issued, counter>>

Undo ==
    /\ removed # {}
    /\ live' = live \cup removed
    /\ retired' = retired \ removed
    /\ removed' = {}
    /\ UNCHANGED <<limit, bits, initial, issued, counter>>

Next == Install \/ Add \/ Delete \/ Undo

Coherent ==
    /\ counter \in 0..5
    /\ issued \subseteq 1..counter
    /\ initial \cap issued = {}
    /\ live \cup removed \subseteq initial \cup issued
    /\ live \cap removed = {}
    /\ Cardinality(removed) <= 1
    /\ bits \ (1..counter) = (initial \cap (1..limit)) \ (1..counter)
    /\ retired = ((initial \ live) \ (1..limit)) \ (1..counter)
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
