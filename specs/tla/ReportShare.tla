--------------------------- MODULE ReportShare ---------------------------
EXTENDS Integers, Sequences, FiniteSets
CONSTANT Limit
VARIABLES headings, line, lo, hi

\* Zero-based half-open search over one visible panel. Equal coordinates
\* are allowed. A result of -1 denotes the topic introduction.
Init ==
    /\ headings \in UNION {[1..n -> 0..Limit] : n \in 0..Limit}
    /\ \A i \in 2..Len(headings) : headings[i-1] <= headings[i]
    /\ line \in -1..(Limit + 1)
    /\ lo = 0 /\ hi = Len(headings)

Next ==
    /\ UNCHANGED <<headings, line>>
    /\ IF lo = hi THEN UNCHANGED <<lo, hi>>
       ELSE LET mid == (lo + hi) \div 2
            IN IF headings[mid+1] <= line
               THEN /\ lo' = mid + 1 /\ hi' = hi
               ELSE /\ lo' = lo /\ hi' = mid

Expected == Cardinality({i \in DOMAIN headings : headings[i] <= line}) - 1
Bounds == /\ 0 <= lo /\ lo <= hi /\ hi <= Len(headings)
          /\ lo - 1 <= Expected /\ Expected <= hi - 1
Found == lo = hi => lo - 1 = Expected
vars == <<headings, line, lo, hi>>
Spec == Init /\ [][Next]_vars /\ WF_vars(Next)
Converges == <>(lo = hi)
========================================================================
