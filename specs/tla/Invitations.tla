----------------------------- MODULE Invitations -----------------------------
\* One mounted editor, up to three live rows and four lifetime IDs.
\* Addresses abstract normalization and syntax as blank (0), malformed (4) or
\* one of three valid keys. Roles distinguish default and changed.
EXTENDS Naturals, Sequences, FiniteSets

VARIABLES rows, issued, preview, firstError
vars == <<rows, issued, preview, firstError>>
Keys == 1..3
Addresses == 0..4
Blank(id) == [id |-> id, address |-> 0, role |-> 0]
Idle == preview = 0 /\ firstError = 0
Ids == {rows[i].id : i \in DOMAIN rows}
Earlier(i) == {rows[j].address : j \in 1..(i-1)}
Errors == {i \in DOMAIN rows :
    rows[i].address \notin Keys \/ rows[i].address \in Earlier(i)}

Init == issued = 1 /\ rows = <<Blank(1)>> /\ Idle

First == IF Errors = {} THEN 0 ELSE
    CHOOSE i \in Errors : \A j \in Errors : i <= j

Revalidate ==
    /\ preview' = 0
    /\ firstError' = IF firstError = 0 THEN 0 ELSE First'

AddOrReset ==
    /\ issued < 4
    /\ issued' = issued + 1
    /\ \/ Len(rows) < 3 /\ rows' = Append(rows, Blank(issued')) /\ Revalidate
       \/ rows' = <<Blank(issued')>> /\ preview' = 0 /\ firstError' = 0

Remove(i) ==
    /\ Len(rows) > 1
    /\ rows' = SubSeq(rows, 1, i-1) \o SubSeq(rows, i+1, Len(rows))
    /\ UNCHANGED issued
    /\ Revalidate

Edit(i) ==
    /\ \E a \in Addresses : rows' = [rows EXCEPT ![i].address = a]
    /\ UNCHANGED issued
    /\ Revalidate

Role(i) ==
    /\ rows' = [rows EXCEPT ![i].role = 1 - @]
    /\ UNCHANGED <<issued, firstError>>
    /\ preview' = 0

Check ==
    /\ UNCHANGED <<rows, issued>>
    /\ preview' = IF Errors = {} THEN Len(rows) ELSE 0
    /\ firstError' = First

Next == AddOrReset \/ Check \/ (\E i \in DOMAIN rows : Remove(i) \/ Edit(i) \/ Role(i))

KeyedRows ==
    /\ Len(rows) \in 1..3
    /\ Ids \subseteq 1..issued
    /\ \A i \in 2..Len(rows) : rows[i-1].id < rows[i].id

\* The first invalid prefix ends at the later occurrence of a duplicate.
ValidPrefix(n) ==
    /\ Earlier(n+1) \subseteq Keys
    /\ Cardinality(Earlier(n+1)) = n

Validation ==
    /\ preview # 0 =>
        /\ preview = Len(rows)
        /\ firstError = 0
        /\ ValidPrefix(preview)
    /\ firstError # 0 =>
        /\ firstError \in DOMAIN rows
        /\ ValidPrefix(firstError-1)
        /\ ~ValidPrefix(firstError)

Safety ==
    [][ /\ rows' # rows => preview' = 0
        /\ (firstError # 0 /\ Ids \intersect Ids' # {}) => firstError' = First'
        /\ (Ids' \ Ids) \subseteq (issued+1)..issued'
        /\ (Ids' # Ids) =>
            SelectSeq(rows, LAMBDA r : r.id \in Ids') =
            SelectSeq(rows', LAMBDA r : r.id \in Ids)
        /\ Ids \intersect Ids' = {} => rows' = <<Blank(issued+1)>>
      ]_vars
=============================================================================
