--------------------------- MODULE PeriodCursor ---------------------------
\* Four representative month lengths. A request is an already resolved
\* destination, including the current date. Month 0 and 5 are sentinels
\* for requests outside the supported calendar. Date arithmetic, selection,
\* browser focus and DOM callbacks are outside this model.
EXTENDS Integers

Lengths == <<31, 28, 29, 30>>
Months == DOMAIN Lengths
Days(m) == 1..Lengths[m]
Dates == UNION {{<<m, d>> : d \in Days(m)} : m \in Months}
Requests == Dates \cup {<<0, 31>>, <<5, 1>>}

VARIABLES cursor, tabs
vars == <<cursor, tabs>>

Paint(m, d) == [i \in Days(m) |-> IF i = d THEN 0 ELSE -1]

Init ==
    /\ cursor = <<1, 1>>
    /\ tabs = Paint(1, 1)

Move(target) ==
    LET m == target[1]
        d == target[2]
        old == cursor[2]
    IN IF m \notin Months \/ target = cursor THEN UNCHANGED vars
       ELSE /\ cursor' = target
            /\ tabs' = IF m = cursor[1]
                       THEN [tabs EXCEPT ![old] = -1, ![d] = 0]
                       ELSE Paint(m, d)

Next == \E target \in Requests : Move(target)

\* Compare the incremental state with the full set of expected days.
UniqueStop ==
    /\ cursor \in Dates
    /\ tabs \in [Days(cursor[1]) -> {-1, 0}]
    /\ {i \in DOMAIN tabs : tabs[i] = 0} = {cursor[2]}

LocalChange ==
    [][cursor'[1] = cursor[1] =>
        \A i \in DOMAIN tabs \ {cursor[2], cursor'[2]} : tabs'[i] = tabs[i]
      ]_vars
=============================================================================
