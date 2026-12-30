--------------------------- MODULE ReportCombo ---------------------------
EXTENDS Naturals, Sequences

\* Two topics have three measurements each, in catalog order. A filter
\* can produce any subset. A stale node may carry the same topic and ID
\* as a current option: live abstracts the ownership check at dispatch.
\* Excludes string matching, focus, browser history and scrolling.
Topics == 1..2
Ids == 1..3
None == 0
Intro(t) == <<t, None>>
Rows(s) == SelectSeq(<<1, 2, 3>>, LAMBDA i : i \in s)
First(s) == IF s = {} THEN None ELSE Rows(s)[1]

VARIABLES topic, expanded, matches, active, destination, tick
page == <<topic, expanded, matches, active, destination>>
\* Make even an ignored Enter or click visible to the action property.
vars == <<page, tick>>

Init ==
    /\ topic \in Topics /\ destination = Intro(topic)
    /\ expanded = FALSE /\ matches = {} /\ active = None
    /\ tick = FALSE

Filter(s) ==
    /\ expanded' = TRUE /\ matches' = s /\ active' = First(s)
    /\ UNCHANGED <<topic, destination>>

Arrow(down) ==
    /\ expanded' = TRUE
    /\ matches' = IF expanded THEN matches ELSE Ids
    /\ LET rows == Rows(matches')
           n == Len(rows)
           i == CHOOSE j \in 1..n : rows[j] = active
       IN active' = IF n = 0 THEN None
                    ELSE IF ~expanded THEN rows[IF down THEN 1 ELSE n]
                    ELSE rows[1 + ((IF down THEN i ELSE i + n - 2) % n)]
    /\ UNCHANGED <<topic, destination>>

Close ==
    /\ expanded' = FALSE /\ matches' = {} /\ active' = None

\* Escape and outside dismissal both leave the route alone.
Dismiss == Close /\ UNCHANGED <<topic, destination>>
Switch(t) == Close /\ topic' = t /\ destination' = Intro(t)

Choose(t, id, live) ==
    IF expanded /\ live /\ t = topic /\ id \in matches
    THEN Close /\ UNCHANGED topic /\ destination' = <<t, id>>
    ELSE UNCHANGED page

Enter == Choose(topic, active, TRUE)
Dispatch ==
    \/ Dismiss \/ Enter
    \/ \E s \in SUBSET Ids : Filter(s)
    \/ \E down \in BOOLEAN : Arrow(down)
    \/ \E t \in Topics : Switch(t)
    \/ \E t \in Topics, id \in 0..4, live \in BOOLEAN : Choose(t, id, live)

Next == Dispatch /\ tick' = ~tick

Valid ==
    /\ topic \in Topics /\ destination \in {topic} \X (Ids \cup {None})
    /\ matches \subseteq Ids
    /\ (~expanded => matches = {})
    /\ IF matches = {} THEN active = None ELSE active \in matches

\* Check index arithmetic against nearest neighbors in the filtered set.
Extreme(s, down) ==
    CHOOSE i \in s : \A j \in s : IF down THEN i <= j ELSE i >= j
Expected(down) ==
    LET ahead == {i \in matches : IF down THEN i > active ELSE i < active}
    IN IF ~expanded THEN Extreme(Ids, down)
       ELSE IF matches = {} THEN None
       ELSE Extreme(IF ahead = {} THEN matches ELSE ahead, down)

Committed(i) == ~expanded' /\ destination' = <<topic, i>> /\ UNCHANGED topic

Check ==
    /\ Dismiss => (~expanded' /\ UNCHANGED <<topic, destination>>)
    /\ \A t \in Topics : Switch(t) => (~expanded' /\ topic' = t /\ destination' = Intro(t))
    /\ \A s \in SUBSET Ids : Filter(s) =>
           /\ expanded' /\ matches' = s /\ UNCHANGED <<topic, destination>>
           /\ active' = IF s = {} THEN None ELSE Extreme(s, TRUE)
    /\ \A down \in BOOLEAN : Arrow(down) =>
           /\ expanded' /\ active' = Expected(down)
           /\ matches' = IF expanded THEN matches ELSE Ids
           /\ UNCHANGED <<topic, destination>>
    /\ Enter => IF active = None THEN UNCHANGED page ELSE Committed(active)
    /\ \A t \in Topics, id \in 0..4, live \in BOOLEAN : Choose(t, id, live) =>
           IF ~live \/ t # topic \/ id \notin matches THEN UNCHANGED page
           ELSE Committed(id)

Behavior == [][Check]_vars
=============================================================================
