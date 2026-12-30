--------------------------- MODULE FlatTile ---------------------------
EXTENDS Integers

\* Half-pixel units. Endpoints are clipped sample centres relative to cx.
\* core = hx - radius after clamping. Fold the vertical geometry into qy.
\* Check every intervening half-step to cover either pixel grid phase.
VARIABLES left, right, core, radius, bw, qy

Max(a, b) == IF a > b THEN a ELSE b
Qx(x) == Max(x, -x) - core
Peak == Max(Qx(left), Qx(right))
TileEligible == Peak <= 0 /\ Peak - radius <= -Max(bw, 1)
FlatRow == Peak <= 0 /\ Peak <= qy

\* Encode coverage in half units and retain the source selection.
\* Equality at d = -bw selects background, including at d = -1.
Color(d) ==
    IF d >= 1 THEN <<0, "clear">>
    ELSE <<IF d <= -1 THEN 2 ELSE 1,
           IF bw > 0 /\ d > -bw THEN "border" ELSE "background">>

\* For qx <= 0 the two scalar SDF branches reduce to max(qx, qy) - r.
\* Verify that precondition separately at each sample. Floating-point
\* rounding, channel arithmetic and blending are outside this model.
Distance(x) == Max(Qx(x), qy) - radius

Init ==
    /\ left \in -4..4
    /\ right \in left..4
    /\ core \in 0..5
    /\ radius \in 0..3
    /\ bw \in 0..4
    /\ qy \in -5..4
    /\ TileEligible \/ FlatRow

Next == UNCHANGED <<left, right, core, radius, bw, qy>>

SameColor ==
    \A x \in left..right :
        /\ Qx(x) <= 0
        /\ Color(Distance(x)) = Color(qy - radius)
        /\ FlatRow => Distance(x) = qy - radius
=======================================================================
