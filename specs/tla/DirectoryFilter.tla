--------------------------- MODULE DirectoryFilter ---------------------------
EXTENDS Naturals, Sequences, FiniteSets

\* One immutable mount. A normalized query is abstracted by its set of
\* matching source indices before applying status. Extension can only
\* remove matches. Text normalization, sorting and DOM work are external.
Order == [source |-> <<1, 2, 3, 4>>,
          asc    |-> <<2, 1, 3, 4>>,
          desc   |-> <<4, 1, 3, 2>>]
Rows == DOMAIN Order.source
Group == <<"active", "away", "active", "invited">>
Statuses == {"all", "active", "away", "invited"}

VARIABLES query, status, sort, indices, bitmap, results

\* Compact the candidates in source order, then project membership
\* through the current permutation. Tied rows 1 and 3 keep source order.
Scan(candidates, q, s) ==
    SelectSeq(candidates, LAMBDA r : r \in q /\ (s = "all" \/ Group[r] = s))
Mark(seq) == [r \in Rows |-> \E i \in DOMAIN seq : seq[i] = r]
Project(bits, key) == SelectSeq(Order[key], LAMBDA r : bits[r])

Init ==
    /\ query = Rows /\ status = "all" /\ sort = "source"
    /\ indices = Order.source /\ bitmap = Mark(indices) /\ results = indices

Refilter(candidates) ==
    /\ indices' = Scan(candidates, query', status')
    /\ bitmap' = Mark(indices')
    /\ UNCHANGED sort

Extend ==
    /\ query' \in SUBSET query
    /\ UNCHANGED status
    /\ Refilter(indices)

\* Backspace, clearing and arbitrary replacement can restore excluded rows.
Replace ==
    /\ query' \in SUBSET Rows
    /\ UNCHANGED status
    /\ Refilter(Order.source)

ChangeStatus ==
    /\ status' \in Statuses
    /\ UNCHANGED query
    /\ Refilter(Order.source)

Resort ==
    /\ sort' \in DOMAIN Order
    /\ UNCHANGED <<query, status, indices, bitmap>>

Next ==
    /\ Extend \/ Replace \/ ChangeStatus \/ Resort
    /\ results' = Project(bitmap', sort')

\* Compare with a full scan in display order, independent of candidates
\* and bitmap. Check the reusable source sequence as well as the output.
ExactFilter ==
    LET eligible == IF status = "all" THEN query
                    ELSE query \cap {r \in Rows : Group[r] = status}
    IN /\ indices = SelectSeq(Order.source, LAMBDA r : r \in eligible)
       /\ bitmap = [r \in Rows |-> r \in eligible]
       /\ results = SelectSeq(Order[sort], LAMBDA r : r \in eligible)
       /\ Len(results) = Cardinality(eligible)
=============================================================================
