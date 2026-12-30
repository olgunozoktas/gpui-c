---------------------------- MODULE SavedRows ----------------------------
EXTENDS Naturals, Sequences, FiniteSets

\* Open Saved panel. Three keys, at most two incarnations per key.
\* A row and its original two controls share one generation. Reconciliation
\* is atomic. Storage, panel visibility and routing are in SavedReports.
\* No DOM event timing, scrolling, or focus callbacks during a move.
Keys == 1..3
Parts == {"link", "remove"}
Ids(s) == {s[i] : i \in DOMAIN s}
Orders == UNION {{s \in [1..n -> Keys] : Cardinality(Ids(s)) = n} : n \in 0..3}
Index(s,k) == CHOOSE i \in DOMAIN s : s[i] = k
Outside == <<0, 0, "outside">>
Toolbar == <<0, 0, "toolbar">>

VARIABLES rows, generation, focus
vars == <<rows, generation, focus>>
Handle(k,p) == <<k, generation[k], p>>
Owned == {Handle(k,p) : k \in Ids(rows), p \in Parts}

Init ==
    /\ rows = <<>>
    /\ generation = [k \in Keys |-> 0]
    /\ focus = Outside

\* Validate the original node even if a retired row with the same public
\* ID and parent has been reattached.
Accept(h) == h[1] \in Ids(rows) /\ generation[h[1]] = h[2]

Move ==
    /\ focus' \in Owned \cup {Outside, Toolbar}
    /\ UNCHANGED <<rows, generation>>

\* A local removal or an arbitrary cross-tab replacement, including a
\* combined removal, insertion and reorder. Keep the focused subcontrol.
Update(s) ==
    /\ \A k \in Ids(s) \ Ids(rows) : generation[k] < 2
    /\ rows' = s
    /\ generation' = [k \in Keys |->
           IF k \in Ids(s) \ Ids(rows) THEN generation[k] + 1 ELSE generation[k]]
    /\ LET k == focus[1]
       IN IF k = 0 \/ k \in Ids(s) THEN UNCHANGED focus
          ELSE IF s = <<>> THEN focus' = Toolbar
          ELSE LET i == Index(rows,k)
                   next == s[IF i <= Len(s) THEN i ELSE Len(s)]
               IN focus' = <<next, generation'[next], focus[3]>>

Next == Move \/ (\E s \in Orders : Update(s))

Ownership ==
    /\ rows \in Orders /\ generation \in [Keys -> 0..2]
    /\ focus \in Owned \cup {Outside, Toolbar}
    /\ \A k \in Ids(rows) : generation[k] > 0
    /\ \A h \in Keys \X (1..2) \X Parts : Accept(h) = (h \in Owned)

\* No new control can use any previously allocated generation. If the
\* focused row disappeared, count preceding rows to check the new slot.
Check ==
    /\ \A k \in Ids(rows) \cap Ids(rows') : generation'[k] = generation[k]
    /\ \A k \in Ids(rows') \ Ids(rows) : generation'[k] > generation[k]
    /\ \A k \in Keys \ Ids(rows') : generation'[k] = generation[k]
    /\ IF focus[1] = 0 \/ focus \in Owned' THEN UNCHANGED focus
       ELSE IF rows' = <<>> THEN focus' = Toolbar
       ELSE /\ focus'[3] = focus[3]
            /\ LET before == Cardinality({i \in DOMAIN rows : i < Index(rows, focus[1])})
                   pos == Index(rows', focus'[1])
               IN pos = before + 1 \/ (pos = Len(rows') /\ pos <= before)

Reconciliation == [][(\E s \in Orders : Update(s)) => Check]_vars
=============================================================================
