---------------------------- MODULE ProjectPages ----------------------------
\* One paged browser. Search and status together select any subset.
\* Two total orders assume ties resolved. DOM lifetime, stale events,
\* metadata and keyboard traversal require separate browser checks.
EXTENDS Naturals, Sequences, FiniteSets

VARIABLES matches, sort, pins, page, cards, focus
vars == <<matches, sort, pins, page, cards, focus>>

Size == 2
Keys == {"a", "b", "c", "d", "e"}
Order == [recent |-> <<"c", "e", "b", "d", "a">>,
          name   |-> <<"a", "b", "c", "d", "e">>]
Results ==
    LET eligible == SelectSeq(Order[sort], LAMBDA k : k \in matches)
    IN SelectSeq(eligible, LAMBDA k : k \in pins) \o
       SelectSeq(eligible, LAMBDA k : k \notin pins)
Pages == (Len(Results) + Size - 1) \div Size
First == IF Pages = 0 THEN 0 ELSE 1
Render ==
    IF page = 0 THEN <<>>
    ELSE SubSeq(Results, (page - 1) * Size + 1,
                IF page = Pages THEN Len(Results) ELSE page * Size)

Shown == {cards[i] : i \in DOMAIN cards}
FilterControl == <<"filter", "">>
SortControl == <<"sort", "">>
PreviousControl == <<"prev", "">>
NextControl == <<"next", "">>
Controls ==
    {FilterControl, SortControl} \cup (IF page > 1 THEN {PreviousControl} ELSE {})
    \cup (IF page < Pages THEN {NextControl} ELSE {})
    \cup ({"open", "pin"} \X Shown)

Init ==
    /\ matches = Keys /\ sort = "recent" /\ pins = {}
    /\ page = First /\ cards = Render /\ focus = FilterControl

MoveFocus ==
    /\ focus' \in Controls
    /\ UNCHANGED <<matches, sort, pins, page, cards>>

Refine ==
    /\ \/ /\ focus = FilterControl /\ matches' \in SUBSET Keys /\ UNCHANGED sort
       \/ /\ focus = SortControl /\ sort' \in DOMAIN Order /\ UNCHANGED matches
    /\ UNCHANGED <<pins, focus>>
    /\ page' = First' /\ cards' = Render'

Navigate ==
    /\ \/ /\ focus = PreviousControl /\ page > 1 /\ page' = page - 1
       \/ /\ focus = NextControl /\ page < Pages /\ page' = page + 1
    /\ UNCHANGED <<matches, sort, pins>>
    /\ cards' = Render' /\ focus' = <<"open", cards'[1]>>

Pin(k) ==
    /\ focus = <<"pin", k>>
    /\ pins' = IF k \in pins THEN pins \ {k} ELSE pins \cup {k}
    /\ UNCHANGED <<matches, sort, focus>>
    /\ LET index == CHOOSE i \in DOMAIN Results' : Results'[i] = k
       IN page' = 1 + ((index - 1) \div Size)
    /\ cards' = Render'

Next == MoveFocus \/ Refine \/ Navigate \/ (\E k \in Shown : Pin(k))

\* Count predecessors independently of the partition and slice in Render.
Rank(k) == CHOOSE i \in DOMAIN Order[sort] : Order[sort][i] = k
Before(a, b) ==
    IF (a \in pins) = (b \in pins) THEN Rank(a) < Rank(b) ELSE a \in pins
ExactPage ==
    /\ focus \in Controls
    /\ IF matches = {}
       THEN page = 0 /\ Pages = 0 /\ cards = <<>>
       ELSE LET offset == (page - 1) * Size
                count == Cardinality(matches)
            IN /\ page \in 1..Pages
               /\ (Pages - 1) * Size < count /\ count <= Pages * Size
               /\ Len(cards) = (IF page < Pages THEN Size ELSE count - offset)
               /\ Shown \subseteq matches
               /\ \A i \in DOMAIN cards :
                    Cardinality({k \in matches : Before(k, cards[i])}) = offset + i - 1

FocusAndPage ==
    [][ /\ pins' # pins =>
            /\ focus' = focus
            /\ \E k \in Shown :
                /\ focus = <<"pin", k>> /\ k \in Shown'
                /\ (pins' \ pins) \cup (pins \ pins') = {k}
        /\ focus \in {FilterControl, SortControl} /\ ~UNCHANGED <<matches, sort, page>> =>
            /\ page' = First' /\ UNCHANGED <<pins, focus>>
        /\ focus \in {PreviousControl, NextControl} /\ page' # page =>
            /\ page' = (IF focus = PreviousControl THEN page - 1 ELSE page + 1)
            /\ focus' = <<"open", cards'[1]>>
            /\ UNCHANGED <<matches, sort, pins>>
      ]_vars
=============================================================================
