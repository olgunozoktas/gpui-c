----------------------- MODULE IdMapRemoveRange -----------------------
EXTENDS Naturals, Sequences

(*
 * One valid range at successful commit. Original positions name unique
 * records, so choosing each home independently covers collisions including
 * wraparound. Rows and slots use one-based positions. The request and
 * changed indices are zero-based. Internal steps are private to commit.
 * Excludes hashing, allocation, paint validation, publication and C memory.
 *)
CONSTANTS Buckets, Capacity
ASSUME Capacity \in 1..(Buckets - 1)
Bins == 0..(Buckets - 1)
Empty == [b \in Bins |-> 0]

VARIABLES homes, first, count, phase, rows, slots, removed, changed
vars == <<homes, first, count, phase, rows, slots, removed, changed>>
Original == [i \in DOMAIN homes |-> i]

Probe(table, ids, id) ==
    LET bin(d) == (homes[id] + d) % Buckets
        stop(d) == LET pos == table[bin(d)]
                   IN IF pos = 0 THEN TRUE ELSE ids[pos] = id
        stops == {d \in Bins : stop(d)}
    IN bin(CHOOSE d \in stops : \A e \in stops : d <= e)

\* Ordered rehash serves as the reference layout, including after a pop.
RECURSIVE Build(_)
Build(ids) ==
    IF ids = <<>> THEN Empty
    ELSE LET n == Len(ids)
             prefix == SubSeq(ids, 1, n - 1)
             table == Build(prefix)
         IN [table EXCEPT ![Probe(table, prefix, ids[n])] = n]

\* Use a nonempty previous removal delta to distinguish a no-op from reset.
Init ==
    /\ homes \in UNION {[1..n -> Bins] : n \in 0..Capacity}
    /\ rows = Original /\ slots = Build(rows)
    /\ changed = <<>> /\ removed = <<Capacity + 1>>
    /\ phase = "ready" /\ first = 0 /\ count = 0

\* Check both strategies on every nonempty range, independent of the
\* runtime cost heuristic. Reset also replays the unchanged prefix.
Begin ==
    /\ phase = "ready"
    /\ first' \in 0..Len(rows)
    /\ count' \in 0..(Len(rows) - first')
    /\ UNCHANGED homes
    /\ IF count' = 0
       THEN /\ phase' = "done" /\ UNCHANGED <<rows, slots, removed, changed>>
       ELSE /\ removed' = SubSeq(rows, first' + 1, first' + count')
            /\ changed' = <<>>
            /\ \/ /\ rows' = <<>> /\ slots' = Empty /\ phase' = "replay"
               \/ /\ UNCHANGED <<rows, slots>> /\ phase' = "undo"

Undo ==
    /\ phase = "undo"
    /\ LET n == Len(rows)
       IN /\ slots' = [slots EXCEPT ![Probe(slots, rows, rows[n])] = 0]
          /\ rows' = SubSeq(rows, 1, n - 1)
          /\ phase' = IF n - 1 = first THEN "replay" ELSE "undo"
    /\ UNCHANGED <<homes, first, count, removed, changed>>

Replay ==
    /\ phase = "replay"
    /\ UNCHANGED <<homes, first, count, removed>>
    /\ LET n == Len(rows)
       IN IF n + count = Len(homes)
          THEN /\ phase' = "done" /\ UNCHANGED <<rows, slots, changed>>
          ELSE LET id == IF n < first THEN Original[n + 1] ELSE Original[n + count + 1]
               IN /\ slots' = [slots EXCEPT ![Probe(slots, rows, id)] = n + 1]
                  /\ rows' = Append(rows, id)
                  /\ changed' = IF n < first THEN changed ELSE Append(changed, n)
                  /\ UNCHANGED phase

Next == Begin \/ Undo \/ Replay \/ (phase = "done" /\ UNCHANGED vars)

OrderedLookup ==
    /\ slots = Build(rows)
    /\ \A i \in DOMAIN rows : slots[Probe(slots, rows, rows[i])] = i

\* Compare the delta to a position-by-position diff of the two views.
ExactResult ==
    phase = "done" =>
    /\ rows = SelectSeq(Original, LAMBDA i : i <= first \/ i > first + count)
    /\ IF count = 0
       THEN removed = <<Capacity + 1>> /\ changed = <<>>
       ELSE LET live == {rows[i] : i \in DOMAIN rows}
                indices == [i \in DOMAIN rows |-> i - 1]
            IN /\ removed = SelectSeq(Original, LAMBDA id : id \notin live)
               /\ changed = SelectSeq(indices, LAMBDA i : rows[i+1] # Original[i+1])
               /\ \A i \in DOMAIN removed : slots[Probe(slots, rows, removed[i])] = 0
=============================================================================
