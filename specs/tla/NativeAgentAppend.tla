------------------------ MODULE NativeAgentAppend ------------------------
EXTENDS Naturals, Sequences

(*
 * One UI thread with fixed reserved capacity. Start immediately after a
 * suffix removal, including removal to empty. The removed ID can be reused.
 * Each ID represents a passive custom record. The index maps live IDs to
 * one-based positions (zero for absent). Public changed indices start at 0.
 *
 * A failed presentation discards the batch, allowing immediate retry.
 * Presenting an invalid frame blocks reads. Recovery models a successful
 * full redraw of the last committed tree. No fairness or progress assumed.
 * Excludes allocation internals, hash probing, renderer internals, revision
 * wrap, borrowed pointers, other producer modes and C implementation errors.
 *)
CONSTANTS Capacity, IDs, MaxBatch
Batches == UNION {[1..n -> IDs] : n \in 0..MaxBatch}
Keys(seq) == {seq[i] : i \in DOMAIN seq}
Unique(seq) == \A i,j \in DOMAIN seq : seq[i] = seq[j] => i = j

VARIABLES rows, lookup, previous, revision, changed, removed, readable,
          phase, base, batch, staged, seen
view == <<rows, lookup, previous, revision, changed, removed>>
scratch == <<phase, base, batch, staged, seen>>
vars == <<view, readable, scratch>>

Idle ==
    /\ phase = "idle" /\ base = 0 /\ batch = <<>>
    /\ staged = <<>> /\ seen = {}

Reset(result) ==
    /\ phase' = result /\ base' = 0 /\ batch' = <<>>
    /\ staged' = <<>> /\ seen' = {}

Init ==
    /\ rows \in {<<>>, <<1>>}
    /\ lookup = [id \in IDs |-> IF id \in Keys(rows) THEN 1 ELSE 0]
    /\ previous = 1 /\ revision = 2 /\ changed = <<>> /\ removed = <<2>>
    /\ readable = TRUE /\ Idle

Begin ==
    /\ phase = "idle"
    /\ base' \in 0..(revision + 1)
    /\ batch' \in Batches
    /\ phase' = IF readable /\ base' = revision /\ Len(batch') <= Capacity - Len(rows)
                THEN "stage" ELSE "reject"
    /\ UNCHANGED <<view, readable, staged, seen>>

Stage ==
    /\ phase = "stage" /\ Len(staged) < Len(batch)
    /\ LET id == batch[Len(staged) + 1]
       IN IF lookup[id] # 0 \/ id \in seen
          THEN /\ phase' = "reject" /\ UNCHANGED <<staged, seen>>
          ELSE /\ staged' = Append(staged, id)
               /\ seen' = seen \cup {id} /\ UNCHANGED phase
    /\ UNCHANGED <<view, readable, base, batch>>

Ready == phase = "stage" /\ staged = batch
Present ==
    /\ Ready \/ phase = "reject"
    /\ readable' = Ready
    /\ IF Ready /\ Len(staged) > 0
       THEN /\ rows' = rows \o staged
            /\ lookup' = [id \in IDs |->
                    IF id \in seen
                    THEN Len(rows) + (CHOOSE i \in DOMAIN staged : staged[i] = id)
                    ELSE lookup[id]]
            /\ previous' = revision /\ revision' = revision + 1
            /\ changed' = [i \in DOMAIN staged |-> Len(rows) + i - 1]
            /\ removed' = <<>>
       ELSE UNCHANGED view
    /\ Reset("presented")

Abort ==
    /\ Ready \/ phase = "reject"
    /\ UNCHANGED <<view, readable>> /\ Reset("aborted")

Finish ==
    /\ phase \in {"presented", "aborted"}
    /\ phase' = "idle"
    /\ UNCHANGED <<view, readable, base, batch, staged, seen>>

FullRetry ==
    /\ phase = "idle" /\ ~readable
    /\ readable' = TRUE /\ UNCHANGED <<view, scratch>>

Next == Begin \/ Stage \/ Present \/ Abort \/ Finish \/ FullRetry
Spec == Init /\ [][Next]_vars

Indexed ==
    /\ Len(rows) <= Capacity /\ Unique(rows)
    /\ \A i \in DOMAIN rows : lookup[rows[i]] = i
    /\ \A id \in IDs \ Keys(rows) : lookup[id] = 0

\* Compare incremental validation against all pairs over the entire request.
Acceptable ==
    /\ readable /\ base = revision
    /\ Len(rows \o batch) <= Capacity /\ Unique(rows \o batch)
Validation ==
    /\ seen = Keys(staged)
    /\ staged = SubSeq(batch, 1, Len(staged))
    /\ (Ready \/ phase = "reject") => (Ready = Acceptable)

Presented == phase # "presented" /\ phase' = "presented"
PublishOnlyOnSuccess == [][(view' # view) => (Presented /\ Ready /\ batch # <<>>)]_vars
ExactAppend == [][(Presented /\ Ready /\ batch # <<>>) =>
    /\ rows' = rows \o batch /\ previous' = revision /\ revision' = revision + 1
    /\ removed' = <<>> /\ Len(changed') = Len(batch)
    /\ \A i \in DOMAIN batch : changed'[i] + 1 = Len(rows) + i]_vars
ReadStatus == [][IF Presented THEN readable' = Acceptable
                  ELSE IF FullRetry THEN readable' ELSE readable' = readable]_vars
=============================================================================
