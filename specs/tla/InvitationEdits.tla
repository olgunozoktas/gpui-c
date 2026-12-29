--------------------------- MODULE InvitationEdits ---------------------------
\* Fixed row order after validation. Abstract normalized inputs as blank (0),
\* valid address keys (1, 2) and malformed (3).
EXTENDS Naturals
CONSTANT Limit
VARIABLES addresses, errors

Rows == 1..Limit
Keys == {1, 2}

\* A valid group contributes at most one row to the repair.
First(a, key) ==
    LET members == {i \in Rows : key \in Keys /\ a[i] = key}
    IN IF members = {} THEN {}
       ELSE {CHOOSE i \in members : \A j \in members : i <= j}

Message(a, i) ==
    IF a[i] = 0 THEN "required"
    ELSE IF a[i] \notin Keys THEN "malformed"
    ELSE IF i \in First(a, a[i]) THEN "ok" ELSE "duplicate"

Init ==
    /\ addresses = [i \in Rows |-> 0]
    /\ errors = [i \in Rows |-> "required"]

Edit(i, key) ==
    LET updated == [addresses EXCEPT ![i] = key]
        \* The old group may promote its next member and the new group
        \* may demote its former first member.
        repair == {i} \cup First(updated, addresses[i]) \cup First(addresses, key)
    IN /\ addresses' = updated
       /\ errors' = [j \in Rows |-> IF j \in repair THEN Message(updated, j)
                                    ELSE errors[j]]

Next == \E i \in Rows, key \in 0..3 : Edit(i, key)

\* Independent reference scan checks the prefix for each duplicate.
MatchesScan ==
    \A i \in Rows :
        errors[i] = CASE addresses[i] = 0 -> "required"
                      [] addresses[i] = 3 -> "malformed"
                      [] OTHER -> IF \E j \in 1..(i-1) : addresses[j] = addresses[i]
                                  THEN "duplicate" ELSE "ok"
=============================================================================
