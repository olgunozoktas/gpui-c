--------------------------- MODULE RoundedSpan ---------------------------
EXTENDS Integers
\* Half-pixel grid centered on the quad. For qx <= 0 the positive horizontal
\* part of the distance vanishes. When qx <= qy the other part is constant.
VARIABLES left, right, halfWidth, qy
Abs(x) == IF x < 0 THEN -x ELSE x
Q(x) == Abs(x) - halfWidth
Eligible(x) == Q(x) <= 0 /\ Q(x) <= qy
Init == /\ left \in -8..8 /\ right \in left..8
        /\ halfWidth \in 0..8 /\ qy \in -8..8
        /\ Eligible(left) /\ Eligible(right)
Next == UNCHANGED <<left, right, halfWidth, qy>>
SameDistance == \A x \in left..right : Eligible(x)
=============================================================================
