------------------------- MODULE WideRedraw -------------------------
EXTENDS Integers, Sequences, FiniteSets

\* Successful runs for a fixed variant and scene in bench_wide_redraw.py.
\* Two warmup pairs, then one or four measured eight-pair phases.
\* The two slots can use the same binary. Omit timing and browser behavior.
Forward == <<"AB", "AA", "BA", "BB", "BA", "AB", "BB", "AA">>
Backward == [k \in 1..8 |-> Forward[9-k]]
VARIABLES plan, visits, block, first
vars == <<plan, visits, block, first>>
Limit == IF Len(plan) = 8 THEN 8 ELSE 32

Init ==
    /\ plan \in {Forward, Backward \o Forward}
    /\ visits = <<>> /\ block = -2 /\ first = <<>>

Step ==
    /\ Len(visits) < Len(plan) /\ block < Limit
    /\ block' = block + 1
    /\ first' = IF block < 0 THEN first
                ELSE Append(first, IF block % 2 = 0 THEN 1 ELSE 2)
    /\ UNCHANGED <<plan, visits>>

Finish ==
    /\ Len(visits) < Len(plan) /\ block = Limit
    /\ visits' = Append(visits, plan[Len(visits)+1])
    /\ block' = -2 /\ first' = <<>> /\ UNCHANGED plan

Next == Step \/ Finish \/ (Len(visits) = Len(plan) /\ UNCHANGED vars)

Orders ==
    /\ visits = SubSeq(plan, 1, Len(visits))
    /\ Len(visits) = Len(plan) =>
        \A order \in {"AA","AB","BA","BB"} :
            Cardinality({k \in DOMAIN visits : visits[k] = order}) = Len(plan) \div 4

TimingSlots ==
    /\ Len(first) = (IF block < 0 THEN 0 ELSE block)
    /\ \A k \in DOMAIN first : first[k] = 1 + ((k-1) % 2)
    /\ \A i \in 1..(Len(first) \div 8), slot \in 1..2 :
        Cardinality({k \in (8*i-7)..(8*i) : first[k] = slot}) = 4
=====================================================================
