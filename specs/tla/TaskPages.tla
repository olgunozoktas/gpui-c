----------------------------- MODULE TaskPages -----------------------------
\* Two independent lanes, zero-based pages and row offsets. Only the lane
\* of the latest deletion is retained. Undo overapproximates ordering by
\* accepting every possible insertion offset in that lane. Reveal models
\* a successful key lookup by its current lane and offset, without editing.
\* Key identity, drafts, focus, node lifetime and dispatch are not modeled.
EXTENDS Naturals, FiniteSets

Lanes == 1..2
Other(l) == 3 - l
Size == 2
Limit == 5
Last(n) == IF n = 0 THEN 0 ELSE (n - 1) \div Size

VARIABLES count, page, removed, action
vars == <<count, page, removed, action>>
Visible == [l \in Lanes |-> {i \in 0..(count[l] - 1) : i \div Size = page[l]}]

Init ==
    /\ count = [l \in Lanes |-> 0]
    /\ page = [l \in Lanes |-> 0]
    /\ removed = 0
    /\ action = <<"init", 0, 0>>

Navigate(l) ==
    /\ \/ /\ page[l] > 0
          /\ page' = [page EXCEPT ![l] = @ - 1]
          /\ action' = <<"prev", l, 0>>
       \/ /\ page[l] < Last(count[l])
          /\ page' = [page EXCEPT ![l] = @ + 1]
          /\ action' = <<"next", l, 0>>
    /\ UNCHANGED <<count, removed>>

Reveal(l) ==
    /\ \E i \in 0..(count[l] - 1) :
        /\ action' = <<"reveal", l, i>>
        /\ page' = [page EXCEPT ![l] = i \div Size]
    /\ UNCHANGED <<count, removed>>

Insert(l) ==
    /\ count[l] < Limit
    /\ count' = [count EXCEPT ![l] = @ + 1]
    /\ \/ /\ action' = <<"add", l, count[l]>>
          /\ UNCHANGED removed
       \/ /\ removed = l
          /\ \E i \in 0..count[l] : action' = <<"undo", l, i>>
          /\ removed' = 0
    /\ page' = [page EXCEPT ![l] = action'[3] \div Size]

Take(l) ==
    LET d == Other(l)
        p == IF page[l] > Last(count[l] - 1) THEN Last(count[l] - 1) ELSE page[l]
    IN /\ \E i \in Visible[l] :
            \/ /\ action' = <<"delete", l, i>>
               /\ count' = [count EXCEPT ![l] = @ - 1]
               /\ page' = [page EXCEPT ![l] = p]
               /\ removed' = l
            \/ /\ count[d] < Limit
               /\ action' = <<"move", l, i>>
               /\ count' = [count EXCEPT ![l] = @ - 1, ![d] = @ + 1]
               /\ page' = [page EXCEPT ![l] = p, ![d] = Last(count'[d])]
               /\ UNCHANGED removed

Next == \E l \in Lanes : Navigate(l) \/ Reveal(l) \/ Insert(l) \/ Take(l)

\* Check page bounds and occupancy independently using interval arithmetic.
Bounded ==
    /\ count \in [Lanes -> 0..Limit]
    /\ removed \in 0..2
    /\ \A l \in Lanes :
        LET start == page[l] * Size
        IN /\ page[l] \in Nat
           /\ IF count[l] = 0 THEN page[l] = 0 ELSE start < count[l]
           /\ Cardinality(Visible[l]) =
              (IF start + Size <= count[l] THEN Size ELSE count[l] - start)

Transitions ==
    [][ LET op == action'[1]
            l == action'[2]
            i == action'[3]
            d == Other(l)
        IN /\ op # "move" => <<count'[d], page'[d]>> = <<count[d], page[d]>>
           /\ op \notin {"undo", "delete"} => UNCHANGED removed
           /\ op = "reveal" =>
               /\ UNCHANGED count
               /\ i \in 0..(count[l] - 1)
               /\ page'[l] * Size <= i
               /\ i < (page'[l] + 1) * Size
               /\ i \in Visible[l] => page'[l] = page[l]
           /\ op \in {"prev", "next"} =>
               /\ UNCHANGED count
               /\ IF op = "prev" THEN page'[l] + 1 = page[l]
                  ELSE page'[l] = page[l] + 1
           /\ op \in {"move", "delete"} =>
               /\ i \in Visible[l]
               /\ count'[l] + 1 = count[l]
               /\ IF page[l] * Size < count'[l] \/ page[l] = 0
                  THEN page'[l] = page[l] ELSE page'[l] + 1 = page[l]
           /\ op = "delete" => removed' = l
           /\ op = "move" =>
               /\ count'[d] = count[d] + 1
               /\ count[d] \in Visible'[d]
           /\ op \in {"add", "undo"} =>
               /\ count'[l] = count[l] + 1
               /\ i \in Visible'[l]
               /\ IF op = "add" THEN i = count[l] ELSE removed = l /\ removed' = 0
      ]_vars
=============================================================================
