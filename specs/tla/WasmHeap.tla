---------------------------- MODULE WasmHeap ----------------------------
EXTENDS Naturals, FiniteSets

(*
 * Serialized aligned_alloc and valid free calls. Half-open ranges in
 * 16-byte units relative to a 64-byte aligned heap base. One header unit
 * immediately precedes each payload. The allocation owns leading padding.
 * Fixed capacity abstracts page growth. No byte contents, machine overflow,
 * invalid pointers, or linked-list representation.
 *)
CONSTANT Capacity
VARIABLES top, holes, live, failed
heap == <<top, holes, live>>
vars == <<heap, failed>>

Init ==
    /\ top = 0
    /\ holes = {}
    /\ live = {}
    /\ failed = <<>>

Range(lo, hi) == [lo |-> lo, hi |-> hi]
Payload(lo, a) == ((lo + a) \div a) * a

Allocate(n, a) ==
    LET fits == {h \in holes : Payload(h.lo, a) + n <= h.hi}
        first == IF fits = {} THEN Range(top, Capacity)
                 ELSE CHOOSE h \in fits : \A k \in fits : h.lo <= k.lo
        p == Payload(first.lo, a)
        stop == p + n
        \* Absorb a one-unit suffix too small for a header and payload.
        endAddr == IF fits # {} /\ stop + 1 = first.hi THEN first.hi ELSE stop
    IN IF stop > Capacity
       THEN /\ failed' = <<n, a>>
            /\ UNCHANGED heap
       ELSE /\ failed' = <<>>
            /\ live' = live \cup {[lo |-> first.lo, hi |-> endAddr,
                                   ptr |-> p, align |-> a, size |-> n]}
            /\ IF fits = {}
               THEN /\ top' = stop
                    /\ UNCHANGED holes
               ELSE /\ holes' = (holes \ {first}) \cup
                         (IF endAddr < first.hi THEN {Range(endAddr, first.hi)} ELSE {})
                    /\ UNCHANGED top

Release(b) ==
    LET left == {h \in holes : h.hi = b.lo}
        right == {h \in holes : h.lo = b.hi}
        lo == IF left = {} THEN b.lo ELSE (CHOOSE h \in left : TRUE).lo
        hi == IF right = {} THEN b.hi ELSE (CHOOSE h \in right : TRUE).hi
        rest == holes \ (left \cup right)
    IN /\ live' = live \ {b}
       /\ failed' = <<>>
       /\ IF hi = top
          THEN /\ top' = lo
               /\ holes' = rest
          ELSE /\ UNCHANGED top
               /\ holes' = rest \cup {Range(lo, hi)}

Next ==
    \/ \E n \in 1..3, a \in {1, 2, 4} : Allocate(n, a)
    \/ \E b \in live : Release(b)

Partition ==
    LET blocks == holes \cup live
    IN /\ top \in 0..Capacity
       /\ \A b \in blocks : b.lo < b.hi /\ b.hi <= top
       /\ \A i \in 0..(top - 1) :
            Cardinality({b \in blocks : b.lo <= i /\ i < b.hi}) = 1

Coalesced ==
    /\ \A h \in holes : h.hi < top /\ h.lo + 2 <= h.hi
    /\ \A h,k \in holes : h.hi # k.lo

Aligned ==
    \A b \in live :
        /\ b.ptr % b.align = 0
        /\ b.ptr - b.lo \in 1..b.align
        /\ b.hi - (b.ptr + b.size) \in 0..1

Restored == live = {} => top = 0 /\ holes = {}

\* Search all payload positions independently of the free list.
NoFalseOOM ==
    failed # <<>> =>
        \A p \in 1..Capacity :
            (p % failed[2] = 0 /\ p + failed[1] <= Capacity) =>
                \E b \in live : b.lo < p + failed[1] /\ p - 1 < b.hi

Rollback == [][failed' # <<>> => UNCHANGED heap]_vars
=============================================================================
