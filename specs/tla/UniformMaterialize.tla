---------------------- MODULE UniformMaterialize ----------------------
EXTENDS Integers

\* Positive integer heights, valid writes, one-based rows. Each allocation
\* attempt can fail. Only the completed pair may replace the uniform list.
CONSTANT Count
Rows == 1..Count
Heights == 1..3
VARIABLES base, values, tree, total, reference, pending, blocks

RECURSIVE LowBit(_), Prefix(_, _), Scan(_, _), Add(_, _, _)
LowBit(i) == IF i % 2 = 1 THEN 1 ELSE 2 * LowBit(i \div 2)
Prefix(t, i) == IF i = 0 THEN 0 ELSE t[i] + Prefix(t, i - LowBit(i))
Scan(v, i) == IF i = 0 THEN 0 ELSE v[i] + Scan(v, i - 1)
Add(t, i, d) ==
    IF i > Count THEN t
    ELSE Add([t EXCEPT ![i] = @ + d], i + LowBit(i), d)

Uniform == [j \in Rows |-> base]
Seed == [j \in Rows |-> base * LowBit(j)]
Published == <<values, tree, total, reference>>
Pair == {"tree", "values"}

Init ==
    /\ base \in Heights
    /\ values = <<>>
    /\ tree = <<>>
    /\ total = Count * base
    /\ reference = Uniform
    /\ pending = <<>>
    /\ blocks = {}

Commit(i, h, v, t) ==
    /\ values' = [v EXCEPT ![i] = h]
    /\ tree' = Add(t, i, h - v[i])
    /\ total' = total + (h - v[i])
    /\ reference' = [reference EXCEPT ![i] = h]
    /\ pending' = <<>>
    /\ blocks' = Pair

Write(i, h) ==
    IF values # <<>> THEN Commit(i, h, values, tree)
    ELSE IF h = base THEN UNCHANGED <<Published, pending, blocks>>
    ELSE /\ pending' = <<i, h>>
         /\ blocks' \in SUBSET Pair
         /\ UNCHANGED Published

Finish ==
    IF blocks = Pair THEN Commit(pending[1], pending[2], Uniform, Seed)
    ELSE /\ blocks' = {}
         /\ pending' = <<>>
         /\ UNCHANGED Published

Next ==
    /\ UNCHANGED base
    /\ IF pending = <<>> THEN \E i \in Rows, h \in Heights : Write(i, h)
                         ELSE Finish

Ownership ==
    IF values = <<>> THEN
        /\ tree = <<>>
        /\ reference = Uniform
        /\ IF pending = <<>> THEN blocks = {} ELSE pending[2] # base
    ELSE /\ blocks = Pair
         /\ pending = <<>>
         /\ DOMAIN tree = Rows
         /\ values = reference

MatchesScan ==
    /\ total = Scan(reference, Count)
    /\ \A i \in 0..Count :
        (IF tree = <<>> THEN i * base ELSE Prefix(tree, i)) = Scan(reference, i)
=======================================================================
