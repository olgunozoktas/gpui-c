------------------------- MODULE NativeAgentPatch -------------------------
EXTENDS Naturals, Sequences

(*
 * One UI thread and a stable list of passive custom nodes. Positions are
 * one-based. Permanent IDs run in reverse order and a Boolean models
 * its mutable payload. The initial full snapshot has revision 1.
 *
 * A failed presentation discards the work in progress. A successful present
 * of an invalid frame blocks reads until a full rebuild succeeds. The last
 * committed bytes and revision survive both cases. Recovery assumes the
 * producer retries full frames and the presenter eventually accepts one.
 *
 * Bounds exclude revision wrap, list edits, interleaved input, allocation
 * details, pointer lifetime, renderer behavior and C implementation errors.
 * Invalid writes are terminal for the transaction, even after a valid prefix.
 *)
CONSTANTS Nodes, MaxRevision
Positions == 1..Nodes
Images == [Positions -> BOOLEAN]
Position(id) == Nodes + 1 - id
VARIABLES image, revision, readable, delta, mode, base, writes, staged, valid
published == <<image, revision, readable, delta>>
scratch == <<mode, base, writes, staged, valid>>
vars == <<published, scratch>>

Idle ==
    /\ mode = "idle" /\ base = 0 /\ writes = <<>>
    /\ staged = image /\ valid = TRUE

Init ==
    /\ image \in Images /\ revision = 1 /\ readable = TRUE
    /\ delta = Positions /\ Idle

BeginPatch(r) ==
    /\ mode = "idle" /\ revision < MaxRevision
    /\ mode' = "patch" /\ base' = r
    /\ valid' = (readable /\ r = revision)
    /\ UNCHANGED <<published, writes, staged>>

Write(id, payload) ==
    /\ mode = "patch" /\ valid
    /\ LET pos == Position(id)
           last == IF Len(writes) = 0 THEN 0 ELSE writes[Len(writes)].pos
       IN /\ valid' = (pos \in Positions /\ pos > last)
          /\ writes' = Append(writes, [pos |-> pos, id |-> id, value |-> payload])
          /\ staged' = IF valid' THEN [staged EXCEPT ![pos] = payload] ELSE staged
    /\ UNCHANGED <<published, mode, base>>

BeginFull ==
    /\ mode = "idle" /\ revision < MaxRevision
    /\ mode' = "full" /\ staged' \in Images
    /\ valid' \in BOOLEAN
    /\ UNCHANGED <<published, base, writes>>

Reset ==
    /\ mode' = "idle" /\ base' = 0 /\ writes' = <<>>
    /\ staged' = image' /\ valid' = TRUE

Present ==
    /\ mode # "idle"
    /\ image' = IF valid THEN staged ELSE image
    /\ revision' = IF valid /\ staged # image THEN revision + 1 ELSE revision
    /\ delta' = IF valid /\ staged # image THEN {p \in Positions : image[p] # staged[p]} ELSE delta
    /\ readable' = valid
    /\ Reset

Abort ==
    /\ mode # "idle"
    /\ UNCHANGED published
    /\ Reset

Next ==
    \/ \E r \in 0..MaxRevision : BeginPatch(r)
    \/ \E id \in 0..(Nodes+1), b \in BOOLEAN : Write(id,b)
    \/ BeginFull \/ Present \/ Abort
    \/ (revision = MaxRevision /\ UNCHANGED vars)

\* Fairness only constrains the recovery property. Safety includes aborted
\* rebuilds, rejected retries and stale revisions even after recovery.
Spec == Init /\ [][Next]_vars /\ WF_vars(Present \/ Abort)
        /\ SF_vars(BeginFull /\ valid') /\ SF_vars(Present /\ mode = "full" /\ valid)

TypeInvariant ==
    /\ image \in Images /\ staged \in Images /\ revision \in 1..MaxRevision
    /\ mode \in {"idle","patch","full"} /\ readable \in BOOLEAN /\ valid \in BOOLEAN
    /\ delta \subseteq Positions
    /\ base \in 0..MaxRevision /\ Len(writes) <= Nodes + 1

\* Independent all-pairs check of the incremental last-position guard.
Validation ==
    mode = "patch" =>
        (valid = (readable /\ base = revision
           /\ \A i \in DOMAIN writes :
                /\ writes[i].pos \in Positions /\ writes[i].id \in Positions /\ writes[i].id + writes[i].pos = Nodes + 1
                /\ \A j \in 1..(i-1) : writes[j].pos < writes[i].pos))

RangeOfWrites == {writes[i] : i \in DOMAIN writes}
PatchContents ==
    (mode = "patch" /\ valid) =>
        /\ \A w \in RangeOfWrites : staged[w.pos] = w.value
        /\ \A p \in Positions \ {w.pos : w \in RangeOfWrites} : staged[p] = image[p]

AtomicPublication == [][(published' # published) =>
    (mode # "idle" /\ mode' = "idle" /\ readable' = valid /\
     image' = (IF valid THEN staged ELSE image))]_vars
RevisionTracksChanges == [][revision' = (IF image' # image THEN revision + 1 ELSE revision)]_vars
ExactDelta == [][IF image' = image THEN delta' = delta
                 ELSE \A p \in Positions : (p \in delta') = (image[p] # image'[p])]_vars
OnlyFullRecovery == [][(~readable /\ readable') => (mode = "full" /\ valid)]_vars
EventuallyReadable == ~readable ~> readable
=============================================================================
