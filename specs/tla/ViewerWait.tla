--------------------------- MODULE ViewerWait ---------------------------
EXTENDS Naturals, Sequences

\* Two pairs in one pass. Both arms open the same modal and force layout.
\* Only the target of decode() changes. A diagnostic pass also posts a
\* task at layout. No assumptions about elapsed time or browser caching.
VARIABLES first, diagnostic, phase, target, decoded, task, samples
vars == <<first, diagnostic, phase, target, decoded, task, samples>>

Init ==
    /\ first \in 0..1
    /\ diagnostic \in BOOLEAN
    /\ phase = "ready"
    /\ target = "none"
    /\ decoded = FALSE
    /\ task = "none"
    /\ samples = <<>>

Open ==
    /\ phase = "ready"
    /\ phase' = "open"
    /\ LET n == Len(samples)
       IN target' = IF n % 2 = first THEN "fresh" ELSE "predecoded"
    /\ decoded' = FALSE
    /\ task' = "none"
    /\ UNCHANGED <<first, diagnostic, samples>>

Layout ==
    /\ phase = "open"
    /\ phase' = "waiting"
    /\ task' = IF diagnostic THEN "posted" ELSE "none"
    /\ UNCHANGED <<first, diagnostic, target, decoded, samples>>

Decode ==
    /\ phase = "waiting" /\ ~decoded
    /\ decoded' = TRUE
    /\ UNCHANGED <<first, diagnostic, phase, target, task, samples>>

Callback ==
    /\ phase = "waiting" /\ task = "posted"
    /\ task' = IF decoded THEN "after" ELSE "before"
    /\ UNCHANGED <<first, diagnostic, phase, target, decoded, samples>>

Advance(src, dst) ==
    /\ phase = src /\ phase' = dst
    /\ UNCHANGED <<first, diagnostic, target, decoded, task, samples>>

Record ==
    /\ phase = "restored"
    /\ samples' = Append(samples, [image |-> target, callback |-> task])
    /\ phase' = IF Len(samples') = 4 THEN "done" ELSE "ready"
    /\ UNCHANGED <<first, diagnostic, target, decoded, task>>

Next ==
    \/ Open \/ Layout \/ Decode \/ Callback
    \/ (decoded /\ task # "posted" /\ Advance("waiting", "closing"))
    \/ Advance("closing", "closed")
    \/ Advance("closing", "failed")  \* close event timeout
    \/ Advance("closed", "restored")
    \/ Advance("closed", "failed")   \* focus lost
    \/ Record
    \/ (phase \in {"done", "failed"} /\ UNCHANGED vars)

Schedule ==
    /\ (phase = "done") <=> (Len(samples) = 4)
    /\ ~diagnostic => task = "none"
    /\ phase = "open" => (~decoded /\ task = "none")
    /\ phase \in {"closing", "closed", "restored"} =>
        (decoded /\ (~diagnostic \/ task \in {"before", "after"}))
    /\ \A i \in DOMAIN samples :
        /\ samples[i].image = IF first = 0
            THEN <<"fresh", "predecoded", "fresh", "predecoded">>[i]
            ELSE <<"predecoded", "fresh", "predecoded", "fresh">>[i]
        /\ samples[i].callback \in IF diagnostic THEN {"before", "after"} ELSE {"none"}

EventOrder ==
    [][ /\ (phase' = "waiting" /\ phase = "open") => (diagnostic <=> task' = "posted")
        /\ (task' \in {"before", "after"} /\ task' # task) =>
            (task = "posted" /\ ((task' = "after") <=> decoded))
        /\ (phase' = "restored") => phase = "closed"
        /\ (phase' = "closed") => phase = "closing"
        /\ (samples' # samples) => phase = "restored"
      ]_vars
=========================================================================
