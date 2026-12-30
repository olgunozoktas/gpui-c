--------------------------- MODULE ViewerPairs ---------------------------
EXTENDS Naturals, Sequences

\* One four-round schedule period. A = baseline, B = candidate.
\* Each arm uses a fresh context for one first open and two repeats.
\* Model successful layout and decode, with close timeout or focus loss.
\* Omit timing, pixels, input hashes and browser internals.
VARIABLES phase, context, theme, arm, cycles, runs
vars == <<phase, context, theme, arm, cycles, runs>>

Init ==
    /\ phase = "ready"
    /\ context = 0
    /\ theme = "none"
    /\ arm = "none"
    /\ cycles = <<>>
    /\ runs = <<>>

Start ==
    LET n == Len(runs)
        round == n \div 4
        lightFirst == round % 4 \in {0, 3}
    IN /\ phase = "ready" /\ n < 16
       /\ context' = context + 1
       /\ theme' = IF ((n \div 2) % 2 = 0) = lightFirst THEN "light" ELSE "dark"
       /\ arm' = IF n % 2 = round % 2 THEN "A" ELSE "B"
       /\ cycles' = <<>>
       /\ phase' = "open"
       /\ UNCHANGED runs

Advance(src, dst) ==
    /\ phase = src /\ phase' = dst
    /\ UNCHANGED <<context, theme, arm, cycles, runs>>

\* Only the queued event, followed by the focus check, admits a sample.
Record ==
    /\ phase = "closed"
    /\ cycles' = Append(cycles, IF cycles = <<>> THEN "first" ELSE "repeat")
    /\ phase' = IF Len(cycles') = 3 THEN "dispose" ELSE "open"
    /\ UNCHANGED <<context, theme, arm, runs>>

Dispose ==
    /\ phase = "dispose"
    /\ runs' = Append(runs, [id |-> context, theme |-> theme, arm |-> arm, samples |-> cycles])
    /\ phase' = IF Len(runs') = 16 THEN "done" ELSE "ready"
    /\ UNCHANGED <<context, theme, arm, cycles>>

Next ==
    \/ Start
    \/ Advance("open", "layout")
    \/ Advance("layout", "decoded")
    \/ Advance("decoded", "closeRequested")
    \/ Advance("closeRequested", "closed")
    \/ Advance("closeRequested", "failed")
    \/ Advance("closed", "failed")
    \/ Record
    \/ Dispose
    \/ (phase \in {"failed", "done"} /\ UNCHANGED vars)

Schedule ==
    /\ (phase = "done") <=> (Len(runs) = 16)
    /\ \A i \in DOMAIN runs :
        /\ runs[i].id = i
        /\ runs[i].samples = <<"first", "repeat", "repeat">>
        /\ runs[i].theme = <<"light", "dark", "dark", "light",
                             "dark", "light", "light", "dark">>[1 + ((i-1) \div 2)]
        /\ runs[i].arm = <<"A", "B", "A", "B", "B", "A", "B", "A">>[1 + ((i-1) % 8)]

EventOrder ==
    [][ /\ (Len(cycles') > Len(cycles)) => phase = "closed"
        /\ (phase' = "closed") => phase = "closeRequested"
        /\ (phase' = "open") => phase \in {"ready", "closed"}
        /\ (runs' # runs) => phase = "dispose"
      ]_vars
==========================================================================
