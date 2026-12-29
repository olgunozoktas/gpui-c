---------------------------- MODULE Interner ----------------------------
EXTENDS Naturals, Sequences

(*
 * One live interner, serialized calls. Distinct keys stand for byte strings
 * (including empty), with symbolic lengths and hashes. Start at 8 buckets
 * instead of 64 to exercise both growth thresholds. Equal hashes, wrapping
 * and a home bucket that changes on doubling exercise duplicate lookup.
 * Addresses are offsets in stable string storage. Allocation failures are
 * nondeterministic. No byte copying, allocator internals or integer limits.
 *)
Hashes == <<7, 15, 7, 0, 3>>
Keys == DOMAIN Hashes
VARIABLES entries, slots, capacity, used, request, result
storage == <<entries, slots, capacity, used>>
vars == <<storage, request, result>>

Empty(n) == [i \in 1..n |-> 0]
Init ==
    /\ entries = <<>>
    /\ slots = Empty(8)
    /\ capacity = 4
    /\ used = 0
    /\ request = 0
    /\ result = 0

\* Probe until the first empty bucket or an exact match.
Probe(table, key) ==
    LET bucket(d) == 1 + ((Hashes[key] + d) % Len(table))
        stops == {d \in 0..(Len(table) - 1) :
                    LET id == table[bucket(d)]
                    IN id = 0 \/ entries[id].key = key}
        first == CHOOSE d \in stops : \A e \in stops : d <= e
    IN bucket(first)

RECURSIVE Rehash(_)
Rehash(i) ==
    IF i = 0 THEN Empty(2 * Len(slots))
    ELSE LET t == Rehash(i - 1)
         IN [t EXCEPT ![Probe(t, entries[i].key)] = i]

Fail(table, cap) ==
    /\ result' = 0
    /\ slots' = table
    /\ capacity' = cap
    /\ UNCHANGED <<entries, used>>

Insert(key, table, cap) ==
    /\ result' = Len(entries) + 1
    /\ slots' = [table EXCEPT ![Probe(table, key)] = result']
    /\ capacity' = cap
    /\ entries' = Append(entries, [key |-> key, address |-> used])
    /\ used' = used + key  \* length (key - 1) plus terminator

Intern(key) ==
    LET id == slots[Probe(slots, key)]
        growBuckets == (Len(entries) + 2) * 10 >= Len(slots) * 7
        growEntries == Len(entries) + 2 >= capacity
        table == IF growBuckets THEN Rehash(Len(entries)) ELSE slots
        cap == IF growEntries THEN 2 * capacity ELSE capacity
    IN /\ request' = key
       /\ IF id # 0
          THEN /\ result' = id
               /\ UNCHANGED storage
          ELSE \/ growBuckets /\ Fail(slots, capacity)
               \/ growEntries /\ Fail(table, capacity)
               \/ Fail(table, cap)  \* string allocation after reserve
               \/ Insert(key, table, cap)

Next == \E k \in Keys : Intern(k)

Reachable ==
    /\ Len(entries) < capacity
    /\ Len(entries) < Len(slots)
    /\ \A b \in DOMAIN slots : slots[b] \in 0..Len(entries)
    /\ \A i \in DOMAIN entries :
        /\ slots[Probe(slots, entries[i].key)] = i
        /\ entries[i].address + entries[i].key <= used
        /\ \A j \in 1..(i - 1) :
             entries[j].address + entries[j].key <= entries[i].address

\* Use the old dense entries as an independent oracle for lookup.
Contract ==
    LET matches == {i \in DOMAIN entries : entries[i].key = request'}
    IN IF matches # {}
       THEN /\ result' \in matches
            /\ UNCHANGED storage
       ELSE IF result' = 0
            THEN UNCHANGED <<entries, used>>
            ELSE /\ result' = Len(entries) + 1
                 /\ Len(entries') = result'
                 /\ entries'[result'].key = request'
                 /\ \A i \in DOMAIN entries : entries'[i] = entries[i]

Stable == [][Contract]_vars
=============================================================================
