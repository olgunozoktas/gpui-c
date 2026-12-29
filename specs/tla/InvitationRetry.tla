--------------------------- MODULE InvitationRetry ---------------------------
\* Compare an invalid draft with every possible silent replacement.
\* 0 blank, 1 malformed, 2 and 3 case variants, 4 another address.
EXTENDS Naturals
CONSTANT Limit
VARIABLES prior, current
Rows == 1..Limit
Drafts == [Rows -> 0..4]
Normalize(v) == IF v = 3 THEN 2 ELSE v
Same == \A i \in Rows : Normalize(prior[i]) = Normalize(current[i])

\* Independent reference uses explicit case equivalence and earlier rows.
Matches(a, b) == (a = b) \/ (a \in {2,3} /\ b \in {2,3})
Messages(d) == [i \in Rows |->
    CASE d[i] = 0 -> "required"
      [] d[i] = 1 -> "malformed"
      [] \E j \in 1..(i-1) : Matches(d[j], d[i]) -> "duplicate"
      [] OTHER -> "ok"]
Invalid(d) == \E i \in Rows : Messages(d)[i] # "ok"
Init == /\ prior \in Drafts /\ Invalid(prior)
        /\ current \in Drafts
Next == UNCHANGED <<prior, current>>
ReuseSafe == Same => Messages(prior) = Messages(current)
=============================================================================
