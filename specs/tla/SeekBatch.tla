--------------------------- MODULE SeekBatch ---------------------------
EXTENDS Naturals

CONSTANTS Width, Passes
VARIABLES trace, pass, index, count, acc
vars == <<trace, pass, index, count, acc>>

\* Each entry abstracts start_index + end_index for one offset.
Init == /\ trace \in [0..(Width - 1) -> {1, 2, 3}]
        /\ pass = 0 /\ index = 0 /\ count = 0 /\ acc = 0

Seek == /\ pass < Passes
        /\ acc' = acc + trace[index]
        /\ count' = count + 1
        /\ IF index + 1 = Width
              THEN /\ pass' = pass + 1 /\ index' = 0
              ELSE /\ pass' = pass /\ index' = index + 1
        /\ UNCHANGED trace

Next == Seek \/ (pass = Passes /\ UNCHANGED vars)

\* Compare the nested loops with a single linear traversal.
RECURSIVE Prefix(_)
Prefix(n) == IF n = 0 THEN 0 ELSE Prefix(n - 1) + trace[(n - 1) % Width]

NoSkippedSeeks == /\ count = pass * Width + index
                  /\ index \in 0..(Width - 1)
                  /\ pass = Passes => count = Passes * Width
Accumulator == acc = Prefix(count)
========================================================================
