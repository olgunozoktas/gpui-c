----------------------------- MODULE FocusRing -----------------------------
EXTENDS Naturals, Sequences

(*
 * Native keyboard ring, one call per step. Four IDs allow a full frame
 * to omit the old target. Repeated registrations occupy separate slots.
 * Null inputs, rejected registrations and empty traversal stutter.
 * This checks ring state only, excluding host focus and pointer dispatch.
 *)
Capacity == 3
Last == Capacity - 1
Ids == 1..4
None == 0

VARIABLES slots, count, focused_idx, has_focus,
          order, prior, cursor
vars == <<slots, count, focused_idx, has_focus, order, prior, cursor>>

Current == IF has_focus /\ focused_idx < count THEN slots[focused_idx] ELSE None
Pending == focused_idx = Capacity

\* Independent sequence reference. Only a visible selection at the end of
\* the preceding frame can be restored. A zero cursor means no selection.
Expected == IF cursor = 0 THEN None ELSE order[cursor]

Init ==
    /\ slots = [i \in 0..Last |-> None]
    /\ count = 0 /\ focused_idx = 0 /\ has_focus = FALSE
    /\ order = <<>> /\ prior = None /\ cursor = 0

BeginFrame ==
    /\ slots' = IF has_focus THEN [slots EXCEPT ![Last] = Current] ELSE slots
    /\ focused_idx' = IF has_focus THEN Capacity ELSE 0
    /\ count' = 0 /\ has_focus' = FALSE
    /\ order' = <<>> /\ prior' = Expected /\ cursor' = 0

Register(id) ==
    /\ count < Capacity
    /\ slots' = [slots EXCEPT ![count] = id]
    /\ count' = count + 1
    \* Compare before overwriting the last slot, including on a full rebuild.
    /\ LET match == Pending /\ slots[Last] = id
       IN /\ has_focus' = (has_focus \/ match)
          /\ focused_idx' = CASE match -> count
                               [] Pending /\ ~match /\ count = Last -> 0
                               [] OTHER -> focused_idx
    /\ order' = Append(order, id)
    /\ cursor' = IF cursor = 0 /\ id = prior THEN Len(order') ELSE cursor
    /\ UNCHANGED prior

Traverse(forward) ==
    /\ count > 0
    /\ has_focus' = TRUE
    /\ focused_idx' =
         IF forward
         THEN IF ~has_focus \/ focused_idx + 1 >= count THEN 0 ELSE focused_idx + 1
         ELSE IF ~has_focus \/ focused_idx = 0 THEN count - 1 ELSE focused_idx - 1
    /\ cursor' = IF forward THEN (cursor % Len(order)) + 1
                 ELSE IF cursor <= 1 THEN Len(order) ELSE cursor - 1
    /\ UNCHANGED <<slots, count, order, prior>>

Next == BeginFrame \/ (\E id \in Ids : Register(id)) \/ (\E f \in BOOLEAN : Traverse(f))
Spec == Init /\ [][Next]_vars

Storage ==
    /\ slots \in [0..Last -> Ids \cup {None}]
    /\ count \in 0..Capacity /\ count = Len(order)
    /\ \A i \in DOMAIN order : slots[i - 1] = order[i]
    /\ focused_idx \in 0..Capacity
    /\ has_focus => focused_idx < count

StableFocus ==
    /\ cursor \in 0..Len(order)
    /\ Current = Expected
    /\ has_focus = (cursor # 0)
    /\ has_focus => focused_idx + 1 = cursor

PendingStorage ==
    /\ Pending <=> (cursor = 0 /\ prior # None /\ count < Capacity)
    /\ Pending => slots[Last] = prior
=============================================================================
