-------------------------- MODULE DashboardPairs --------------------------
EXTENDS Naturals, Sequences

\* Two worker generations suffice to deliver old callbacks during a retry.
\* Variant 0 or 1 leads alternating pairs. The first pair is warmup only.
VARIABLES phase, worker, runs, exported, ignored
data == <<phase, worker, runs, exported>>
Workers == 1..2
Init ==
    /\ phase = "idle" /\ worker = 0 /\ runs = <<>>
    /\ exported = <<>> /\ ignored = FALSE

Start ==
    /\ phase = "idle" /\ worker < 2
    /\ phase' = "active" /\ worker' = worker + 1
    /\ ignored' = FALSE /\ UNCHANGED <<runs, exported>>

Clear(target) ==
    /\ phase' = target /\ runs' = <<>> /\ exported' = <<>>
    /\ ignored' = FALSE /\ UNCHANGED worker

Accept(hash) ==
    LET n == Len(runs)
        variant == ((n \div 2) + (n % 2)) % 2
    IN /\ runs' = Append(runs, [variant |-> variant, hash |-> hash])
       /\ phase' = IF n = 9 THEN "success" ELSE "active"
       /\ ignored' = FALSE /\ UNCHANGED <<worker, exported>>

\* Zero represents a worker error. Two distinct hashes model disagreement.
Callback(id, hash) ==
    IF phase # "active" \/ id # worker
    THEN ignored' = TRUE /\ UNCHANGED data
    ELSE IF hash = 0 \/ (runs # <<>> /\ Head(runs).hash # hash)
         THEN Clear("aborted")
         ELSE Accept(hash)

Export ==
    /\ phase = "success"
    /\ exported' = SubSeq(runs, 3, 10)
    /\ ignored' = FALSE /\ UNCHANGED <<phase, worker, runs>>

Next ==
    \/ Start \/ Export \/ Clear("idle")
    \/ (phase = "active" /\ Clear("aborted"))  \* Cancel
    \/ \E id \in 1..worker, hash \in 0..2 : Callback(id, hash)

Complete ==
    /\ (phase = "success") <=> (Len(runs) = 10)
    /\ phase = "active" => worker \in Workers /\ Len(runs) < 10
    /\ phase \in {"idle", "aborted"} => runs = <<>>
    /\ exported # <<>> => phase = "success" /\ exported = Tail(Tail(runs))

Matching ==
    \A i \in 1..Len(runs) :
        /\ runs[i].hash = Head(runs).hash /\ runs[i].hash \in 1..2
        /\ runs[i].variant = <<0,1,1,0,0,1,1,0,0,1>>[i]

StaleIgnored == [][ignored' => UNCHANGED data]_<<data, ignored>>
=============================================================================
