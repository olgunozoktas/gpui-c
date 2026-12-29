--------------------------- MODULE InvitationLabels ---------------------------
\* Model the synchronous backward pass between two public operations.
EXTENDS Naturals, Sequences
CONSTANT Limit
VARIABLES rows, issued, first, cursor
vars == <<rows, issued, first, cursor>>
Row(key, number) == [id |-> key, label |-> number]
Init == /\ rows = <<Row(1, 1)>> /\ issued = 1 /\ first = 0 /\ cursor = 0

Add == /\ issued < Limit
       /\ rows' = Append(rows, Row(issued + 1, Len(rows) + 1))
       /\ issued' = issued + 1
       /\ UNCHANGED <<first, cursor>>
Remove(i) ==
    /\ Len(rows) > 1
    /\ rows' = SubSeq(rows, 1, i-1) \o SubSeq(rows, i+1, Len(rows))
    /\ first' = IF i = Len(rows) THEN 0 ELSE i
    /\ cursor' = IF i = Len(rows) THEN 0 ELSE Len(rows)-1
    /\ UNCHANGED issued
Relabel ==
    /\ cursor > 0
    /\ rows' = [rows EXCEPT ![cursor].label = cursor]
    /\ cursor' = IF cursor = first THEN 0 ELSE cursor-1
    /\ first' = IF cursor = first THEN 0 ELSE first
    /\ UNCHANGED issued

Next == IF cursor > 0 THEN Relabel ELSE
    Add \/ (\E i \in DOMAIN rows : Remove(i)) \/ UNCHANGED vars

Numbering ==
    /\ Len(rows) \in 1..issued
    /\ (first = 0 /\ cursor = 0) \/ (first \in 1..cursor /\ cursor <= Len(rows))
    /\ \A i \in DOMAIN rows :
        /\ rows[i].label = (IF i \in first..cursor THEN i+1 ELSE i)
        /\ rows[i].id \in 1..issued
        /\ i > 1 => rows[i-1].id < rows[i].id
Spec == Init /\ [][Next]_vars /\ WF_vars(Relabel)
Finishes == (cursor > 0) ~> (cursor = 0)
=============================================================================
