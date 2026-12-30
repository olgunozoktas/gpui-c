--------------------------- MODULE CodeInsertion ---------------------------
EXTENDS Naturals, Sequences

\* One insertion at any legal zero-based, half-open selection. Tokens label
\* digit origins so duplication, loss and reordering are observable regardless
\* of the actual digits. Non-digits contribute zero tokens. Seven represents
\* any input longer than the six usable digits after filtering.
Limit == 6
Pending == Limit + 2
Original(n) == [i \in 1..n |-> i]
Incoming(n) == [i \in 1..n |-> Limit + i]

VARIABLES value, start, finish, complete, offered
vars == <<value, start, finish, complete, offered>>

Init ==
    /\ value \in {Original(n) : n \in 0..Limit}
    /\ start \in 0..Len(value)
    /\ finish \in start..Len(value)
    /\ complete = (Len(value) = Limit)
    /\ offered = Pending

Insert(n) ==
    LET room == Limit - Len(value) + finish - start
        take == IF n < room THEN n ELSE room
    IN /\ offered' = n
       /\ IF take = 0 THEN UNCHANGED <<value, start, finish, complete>>
          ELSE /\ value' = SubSeq(value, 1, start) \o Incoming(take)
                            \o SubSeq(value, finish + 1, Len(value))
               /\ start' = start + take
               /\ finish' = start'
               /\ complete' = (Len(value') = Limit)

Next == IF offered = Pending
        THEN \E n \in 0..(Limit + 1) : Insert(n)
        ELSE UNCHANGED vars

Valid ==
    /\ Len(value) <= Limit
    /\ start \in 0..Len(value)
    /\ finish \in start..Len(value)
    /\ complete = (Len(value) = Limit)

\* Check the result by position, independently of the concatenation.
Correct ==
    LET tail == Len(value) - finish
    IN IF offered' = 0 \/ start + tail = Limit
       THEN UNCHANGED <<value, start, finish, complete>>
       ELSE /\ start' = finish'
            /\ start' > start
            /\ start' <= start + offered'
            /\ start' = start + offered' \/ Len(value') = Limit
            /\ Len(value') = start' + tail
            /\ \A i \in 1..start : value'[i] = value[i]
            /\ \A i \in (start + 1)..start' : value'[i] = Limit + (i - start)
            /\ \A i \in 1..tail : value'[start' + i] = value[finish + i]

Preserve == [][offered = Pending => Correct]_vars
=============================================================================
