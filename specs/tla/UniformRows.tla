--------------------------- MODULE UniformRows ---------------------------
EXTENDS Naturals
VARIABLES n, height, cursor, sum
RECURSIVE Span(_)
Span(i) == IF i % 2 = 1 THEN 1 ELSE 2 * Span(i \div 2)
Init == /\ n \in 1..128 /\ height \in 0..16
        /\ cursor = n /\ sum = 0
Next == IF cursor = 0 THEN UNCHANGED <<n, height, cursor, sum>>
        ELSE /\ cursor' = cursor - Span(cursor)
             /\ sum' = sum + height * Span(cursor)
             /\ UNCHANGED <<n, height>>
Prefix == /\ cursor \in 0..n
          /\ sum + cursor * height = n * height
          /\ IF cursor = 0 THEN sum = n * height
             ELSE Span(cursor) \in 1..cursor
=============================================================================
