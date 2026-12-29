---------------------------- MODULE TeamDirectory ----------------------------
EXTENDS Naturals, Sequences, FiniteSets

\* One mount. Numbers identify source rows, never display positions.
\* Search and status together can return any subset. Sort values for
\* rows 1 and 3 tie. Browser ownership, focus and callbacks are out of scope.
Rows == 1..4
Enabled == Rows \ {2}
Size == 2
RowEvent == <<"row1", "row2", "row3", "row4">>
Value == <<2, 1, 2, 3>>
Orders == [source |-> <<1, 2, 3, 4>>,
           asc    |-> <<2, 1, 3, 4>>,
           desc   |-> <<4, 1, 3, 2>>]

VARIABLES matches, sort, page, selected, event
view == <<matches, sort, page>>
vars == <<view, selected, event>>

Results == SelectSeq(Orders[sort], LAMBDA r : r \in matches)
Pages == (Len(Results) + Size - 1) \div Size
First == IF Pages = 0 THEN 0 ELSE 1
Visible ==
    IF page = 0 THEN <<>>
    ELSE SubSeq(Results, (page - 1) * Size + 1,
                IF page = Pages THEN Len(Results) ELSE page * Size)
Shown == {Visible[i] : i \in DOMAIN Visible}
Eligible == Shown \cap Enabled
Count == Cardinality(Eligible \cap selected)
Header ==
    CASE Eligible = {} -> "disabled"
      [] Count = 0 -> "none"
      [] Count = Cardinality(Eligible) -> "all"
      [] OTHER -> "mixed"

Defaults == matches = Rows /\ sort = "source" /\ page = 1 /\ selected = {}
Init == Defaults /\ event = "mount"

Refine ==
    /\ \/ /\ event' = "filter" /\ matches' \in SUBSET Rows /\ UNCHANGED sort
       \/ /\ event' = "sort" /\ sort' \in DOMAIN Orders /\ UNCHANGED matches
    /\ page' = First'
    /\ UNCHANGED selected

Navigate ==
    /\ event' = "navigate"
    /\ \/ /\ page < Pages /\ page' = page + 1
       \/ /\ page > 1 /\ page' = page - 1
    /\ UNCHANGED <<matches, sort, selected>>

Select ==
    /\ UNCHANGED view
    /\ \/ \E r \in Eligible :
              /\ event' = RowEvent[r]
              /\ selected' = IF r \in selected THEN selected \ {r} ELSE selected \cup {r}
       \/ /\ event' = "bulk" /\ Header # "disabled"
          /\ selected' = IF Header = "all" THEN selected \ Eligible ELSE selected \cup Eligible
       \/ /\ event' = "clear" /\ selected' = {}

Next ==
    IF event = "destroy" THEN UNCHANGED vars
    ELSE \/ Refine \/ Navigate \/ Select
         \/ /\ event' = "reset" /\ matches' = Rows /\ sort' = "source"
            /\ page' = 1 /\ selected' = {}
         \/ /\ event' = "destroy" /\ matches' = {} /\ page' = 0
            /\ selected' = {} /\ UNCHANGED sort

\* Independent of the precomputed orders and sequence slice.
Before(a, b) ==
    IF sort = "source" \/ Value[a] = Value[b] THEN a < b
    ELSE IF sort = "asc" THEN Value[a] < Value[b] ELSE Value[a] > Value[b]
Directory ==
    /\ selected \subseteq Enabled
    /\ IF matches = {} THEN page = 0 /\ Visible = <<>>
       ELSE LET offset == (page - 1) * Size
                total == Cardinality(matches)
            IN /\ page \in 1..Pages /\ offset < total
               /\ Len(Visible) = (IF total > offset + Size THEN Size ELSE total - offset)
               /\ Shown \subseteq matches
               /\ \A i \in DOMAIN Visible :
                    Cardinality({r \in matches : Before(r, Visible[i])}) = offset + i - 1
    /\ (Header = "disabled") = (Shown \subseteq (Rows \ Enabled))
    /\ (Header = "mixed") = (Eligible \cap selected # {} /\ Eligible \ selected # {})
    /\ event = "destroy" => Shown = {} /\ selected = {}

Selection ==
    [][ /\ event' \in {"sort", "filter", "navigate"} => UNCHANGED selected
        /\ event' \in {"sort", "filter"} => page' = (IF matches' = {} THEN 0 ELSE 1)
        /\ \A r \in Rows : event' = RowEvent[r] =>
             /\ r \in Eligible
             /\ (selected' \ selected) \cup (selected \ selected') = {r}
        /\ event' = "bulk" =>
             /\ Eligible # {}
             /\ selected' \ Eligible = selected \ Eligible
             /\ \A r \in Eligible : (r \in selected') = ~(Eligible \subseteq selected)
        /\ event' = "clear" => selected' = {} /\ UNCHANGED view
        /\ event' = "reset" => Defaults'
        /\ event = "destroy" => UNCHANGED vars
      ]_vars
=============================================================================
