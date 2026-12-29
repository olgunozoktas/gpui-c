--------------------------- MODULE ProjectBrowser ---------------------------
\* One mounted browser, three fixed public keys and two status groups.
\* Search is abstracted to any matching subset. The two total orders
\* assume ties have been resolved. DOM identity, text matching, tab order
\* and accessibility metadata need separate browser tests.
EXTENDS Naturals, Sequences, FiniteSets

VARIABLES query, status, pins, sort, view, rows, focus
vars == <<query, status, pins, sort, view, rows, focus>>

Keys == {"a", "b", "c"}
Group(k) == IF k = "b" THEN "review" ELSE "design"
Order == [name |-> <<"a", "b", "c">>, recent |-> <<"c", "a", "b">>]
\* A nonempty query can still match every key and should allow reset.
Blank == [active |-> FALSE, matches |-> Keys]
Queries == {Blank} \cup [active : {TRUE}, matches : SUBSET Keys]
Visible == {k \in query.matches : status = "all" \/ Group(k) = status}
Shown == {rows[i] : i \in DOMAIN rows}
Filtered == query.active \/ status # "all"

\* Stable partition of the selected base order.
Render ==
    LET eligible == SelectSeq(Order[sort], LAMBDA k : k \in Visible)
    IN SelectSeq(eligible, LAMBDA k : k \in pins) \o
       SelectSeq(eligible, LAMBDA k : k \notin pins)

Init ==
    /\ query = Blank /\ status = "all" /\ pins = {}
    /\ sort = "recent" /\ view = "grid"
    /\ rows = Render /\ focus = "search"

\* A key in focus represents its pin button, independent of position.
\* Abstract keyboard travel to a currently reachable control.
Controls == {"search", "status", "sort", "grid", "list"} \cup Shown
            \cup (IF Filtered THEN {"reset"} ELSE {})
MoveFocus ==
    /\ focus' \in Controls
    /\ UNCHANGED <<query, status, pins, sort, view, rows>>

Filter ==
    /\ \/ /\ focus = "search" /\ query' \in Queries
          /\ UNCHANGED <<status, focus>>
       \/ /\ focus = "status" /\ status' \in {"all", "design", "review"}
          /\ UNCHANGED <<query, focus>>
       \/ /\ focus = "reset"
          /\ query' = Blank /\ status' = "all" /\ focus' = "search"
    /\ UNCHANGED <<pins, sort, view>>
    /\ rows' = Render'

Sort ==
    /\ focus = "sort" /\ sort' \in DOMAIN Order
    /\ UNCHANGED <<query, status, pins, view, focus>>
    /\ rows' = Render'

ChangeView ==
    /\ focus \in {"grid", "list"} /\ view' = focus
    /\ UNCHANGED <<query, status, pins, sort, focus, rows>>

Pin ==
    /\ focus \in Shown
    /\ pins' = IF focus \in pins THEN pins \ {focus} ELSE pins \cup {focus}
    /\ UNCHANGED <<query, status, sort, view, focus>>
    /\ rows' = Render'

Next == MoveFocus \/ Filter \/ Sort \/ ChangeView \/ Pin

ExactResults ==
    /\ Shown = Visible
    /\ Len(rows) = Cardinality(Visible)
    /\ focus \in Controls

Rank(k) == CHOOSE i \in DOMAIN Order[sort] : Order[sort][i] = k
PinnedFirst ==
    \A i, j \in DOMAIN rows : i < j =>
        IF (rows[i] \in pins) = (rows[j] \in pins)
        THEN Rank(rows[i]) < Rank(rows[j])
        ELSE rows[i] \in pins

StableActions ==
    [][ /\ pins' # pins =>
            /\ focus' = focus /\ focus \in Visible
            /\ (pins' \ pins) \cup (pins \ pins') = {focus}
            /\ SelectSeq(rows, LAMBDA k : k # focus) =
               SelectSeq(rows', LAMBDA k : k # focus)
        /\ view' # view => UNCHANGED <<rows, query, status, pins, sort>>
        /\ focus = "reset" /\ ~UNCHANGED <<query, status>> =>
            /\ ~Filtered' /\ focus' = "search"
            /\ UNCHANGED <<pins, sort, view>>
      ]_vars
=============================================================================
