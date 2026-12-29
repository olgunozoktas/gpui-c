------------------------------- MODULE Inbox --------------------------------
\* Fixed source order and public keys. All initial read patterns are possible.
\* Focus, DOM node lifetime, input validation and dispatch are outside scope.
EXTENDS Naturals, Sequences, FiniteSets

Items == <<"e", "b", "d", "a", "c">>
Keys == {Items[i] : i \in DOMAIN Items}
Size == 2
Filters == {"all", "unread"}

VARIABLES unread, count, filter, page, action
vars == <<unread, count, filter, page, action>>

Matches == SelectSeq(Items, LAMBDA k : filter = "all" \/ k \in unread)
Last(n) == IF n = 0 THEN 0 ELSE (n - 1) \div Size
Start == page * Size
Visible == SubSeq(Matches, Start + 1,
                  IF Start + Size < Len(Matches) THEN Start + Size ELSE Len(Matches))
Shown == {Visible[i] : i \in DOMAIN Visible}

Init ==
    /\ unread \in SUBSET Keys
    /\ count = Cardinality(unread)
    /\ filter = "all"
    /\ page = 0
    /\ action = <<"init", "">>

SelectFilter ==
    /\ filter' \in Filters
    /\ page' = 0
    /\ action' = <<"filter", filter'>>
    /\ UNCHANGED <<unread, count>>

Navigate ==
    /\ UNCHANGED <<unread, count, filter>>
    /\ \/ /\ page > 0
          /\ page' = page - 1
          /\ action' = <<"prev", "">>
       \/ /\ page < Last(Len(Matches))
          /\ page' = page + 1
          /\ action' = <<"next", "">>

Update ==
    /\ UNCHANGED filter
    /\ \/ \E k \in Shown :
            /\ action' = <<"toggle", k>>
            /\ IF k \in unread
               THEN unread' = unread \ {k} /\ count' = count - 1
               ELSE unread' = unread \cup {k} /\ count' = count + 1
       \/ /\ count > 0
          /\ action' = <<"readAll", "">>
          /\ unread' = {}
          /\ count' = 0
    /\ LET last == Last(Len(Matches'))
       IN page' = IF page > last THEN last ELSE page

Next == SelectFilter \/ Navigate \/ Update

\* Check each key's page using its rank among eligible source items.
Eligible == IF filter = "all" THEN Keys ELSE unread
Rank(i) == Cardinality({j \in 1..(i - 1) : Items[j] \in Eligible})
PagingAndCounts ==
    /\ unread \subseteq Keys
    /\ count = Cardinality(unread)
    /\ filter \in Filters
    /\ Len(Matches) = Cardinality(Eligible)
    /\ page \in Nat
    /\ IF Eligible = {} THEN page = 0 ELSE Start < Cardinality(Eligible)
    /\ Shown \subseteq Eligible
    /\ Cardinality(Shown) = Len(Visible)
    /\ Len(Visible) <= Size
    /\ \A i \in DOMAIN Items :
        LET r == Rank(i)
        IN Items[i] \in Eligible /\ Start <= r /\ r < Start + Size =>
            /\ r - Start + 1 \in DOMAIN Visible
            /\ Visible[r - Start + 1] = Items[i]

Transitions ==
    [][ LET op == action'[1]
            k == action'[2]
        IN /\ op = "filter" => page' = 0 /\ filter' = k
           /\ op # "filter" => UNCHANGED filter
           /\ op = "prev" => page' + 1 = page
           /\ op = "next" => page' = page + 1
           /\ op \in {"prev", "next", "filter"} => UNCHANGED unread
           /\ op = "readAll" => unread' = {}
           /\ op = "toggle" =>
               /\ k \in Shown
               /\ {j \in Keys : (j \in unread) # (j \in unread')} = {k}
           /\ op \in {"toggle", "readAll"} =>
               IF Start < Cardinality(Eligible') THEN page' = page
               ELSE Eligible' = {} \/ page' + 1 = page
      ]_vars
=============================================================================
