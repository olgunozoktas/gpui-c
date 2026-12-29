-------------------------- MODULE IdMapTruncate --------------------------
EXTENDS Naturals, Sequences

(*
 * Fixed allocation, unique IDs. Each dense position represents a distinct
 * live ID. Only its home bucket matters, so equal homes model collisions.
 * Each pop removes one suffix entry. Repeating it covers every shorter
 * prefix, including empty. Appends can reuse the same homes or new ones.
 * This omits hashing, duplicate validation, resizing and frame publication.
 *)
CONSTANTS Buckets, Capacity
ASSUME Capacity \in 1..(Buckets - 1)
Indices == 0..(Buckets - 1)
VARIABLES homes, slots

Init ==
    /\ homes = <<>>
    /\ slots = [b \in Indices |-> 0]

Bucket(home, distance) == (home + distance) % Buckets

\* Probe to the first empty bucket or the requested one-based position.
Probe(home, pos) ==
    LET stops == {d \in Indices : slots[Bucket(home, d)] \in {0, pos}}
        first == CHOOSE d \in stops : \A e \in stops : d <= e
    IN Bucket(home, first)

Insert(home) ==
    /\ Len(homes) < Capacity
    /\ homes' = Append(homes, home)
    /\ slots' = [slots EXCEPT ![Probe(home, Len(homes) + 1)] = Len(homes) + 1]

Pop ==
    /\ Len(homes) > 0
    /\ LET last == Len(homes)
       IN /\ homes' = SubSeq(homes, 1, last - 1)
          /\ slots' = [slots EXCEPT ![Probe(homes[last], last)] = 0]

Next == Pop \/ (\E home \in Indices : Insert(home))

\* No stale positions. Every live position can be found before a gap,
\* even when a cluster wraps from the final bucket back to zero.
Reachable ==
    /\ slots \in [Indices -> 0..Len(homes)]
    /\ \A pos \in DOMAIN homes : slots[Probe(homes[pos], pos)] = pos
=============================================================================
