------------------------- MODULE DashboardOrder -------------------------
EXTENDS Integers, Sequences, FiniteSets

\* Successful schedules in scripts/bench_dashboard_pairs.py at the minimum
\* and default sizes. One transition executes both arms of a block.
\* Omit browser behavior, frame checks, timing and statistical inference.
VARIABLES visits, blocks, loads, i, warm, rows
vars == <<visits, blocks, loads, i, warm, rows>>
AB == <<"a", "b">>
BA == <<"b", "a">>
LoadOrder == IF Len(loads) % 2 = 0 THEN AB ELSE BA

Init ==
    /\ visits \in {2, 10} /\ blocks \in {2, 16}
    /\ loads = <<>> /\ i = -4 /\ warm = <<>> /\ rows = <<>>

Block ==
    LET arms == IF i % 2 = 0 THEN LoadOrder ELSE <<LoadOrder[2], LoadOrder[1]>>
        pair == [index |-> i, arms |-> arms]
    IN /\ Len(loads) < visits /\ i < blocks
       /\ warm' = IF i < 0 THEN Append(warm, pair) ELSE warm
       /\ rows' = IF i >= 0 THEN Append(rows, pair) ELSE rows
       /\ i' = i + 1
       /\ UNCHANGED <<visits, blocks, loads>>

FinishVisit ==
    /\ Len(loads) < visits /\ i = blocks
    /\ loads' = Append(loads, LoadOrder)
    /\ i' = -4 /\ warm' = <<>> /\ rows' = <<>>
    /\ UNCHANGED <<visits, blocks>>

Next ==
    \/ Block
    \/ FinishVisit
    \/ (Len(loads) = visits /\ UNCHANGED vars)

VisitBalance ==
    /\ \A v \in DOMAIN loads : loads[v] = <<AB, BA>>[1 + ((v-1) % 2)]
    /\ Len(loads) = visits =>
        \A arm \in {"a", "b"} :
            Cardinality({v \in DOMAIN loads : loads[v][1] = arm}) = visits \div 2

Ordered(seq, start) ==
    \A k \in DOMAIN seq :
        /\ seq[k].index = start + k - 1
        /\ seq[k].arms = <<AB, BA>>[1 + ((Len(loads) + k - 1) % 2)]

Balanced(seq) ==
    \A arm \in {"a", "b"}, slot \in 1..2 :
        Cardinality({k \in DOMAIN seq : seq[k].arms[slot] = arm}) = Len(seq) \div 2

BlockBalance ==
    /\ Len(warm) + Len(rows) = i + 4
    /\ Ordered(warm, -4) /\ Ordered(rows, 0)
    /\ i < 0 => rows = <<>>
    /\ i >= 0 => Len(warm) = 4 /\ Balanced(warm)
    /\ i = blocks => Len(rows) = blocks /\ Balanced(rows)
=========================================================================
