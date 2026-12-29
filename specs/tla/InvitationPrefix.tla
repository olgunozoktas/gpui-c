--------------------------- MODULE InvitationPrefix --------------------------
\* Fixed row order. 0 blank, 1 malformed, 2 and 3 case variants,
\* 4 and 5 distinct valid addresses. A replacement can clear all errors.
EXTENDS Naturals
CONSTANT Limit
VARIABLES prior, current
Rows == 1..Limit
Drafts == [Rows -> 0..5]
Normalize(v) == IF v = 3 THEN 2 ELSE v

\* Full scan oracle uses raw values and explicit case equivalence.
Matches(a, b) == a = b \/ (a \in {2, 3} /\ b \in {2, 3})
Message(d, i) ==
    CASE d[i] = 0 -> "required"
      [] d[i] = 1 -> "malformed"
      [] \E j \in 1..(i-1) : Matches(d[j], d[i]) -> "duplicate"
      [] OTHER -> "ok"

Invalid(d) == \E i \in Rows : Message(d, i) # "ok"
Init == /\ prior \in {d \in Drafts : Invalid(d)}
        /\ current \in Drafts
Next == UNCHANGED <<prior, current>>

\* Stop reuse at the first changed key or classification.
Split == CHOOSE i \in 1..(Limit+1) :
    /\ \A j \in 1..(i-1) : Normalize(prior[j]) = Normalize(current[j])
    /\ IF i > Limit THEN TRUE ELSE Normalize(prior[i]) # Normalize(current[i])

\* Drop old suffix memberships and append new members in row order.
Group(key, split) ==
    {j \in 1..(split-1) : Normalize(prior[j]) = key}
    \cup {j \in split..Limit : Normalize(current[j]) = key}

Recheck(i, split) ==
    LET key == Normalize(current[i])
    IN CASE i < split -> Message(prior, i)
         [] key = 0 -> "required"
         [] key = 1 -> "malformed"
         [] OTHER -> IF \E j \in Group(key, split) : j < i
                     THEN "duplicate" ELSE "ok"

MatchesScan ==
    LET split == Split
    IN /\ \A i \in Rows : Recheck(i, split) = Message(current, i)
       /\ \A key \in {2, 4, 5} :
              Group(key, split) = {j \in Rows : Matches(current[j], key)}
=============================================================================
