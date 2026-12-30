-------------------------- MODULE DashboardMirror --------------------------
EXTENDS Naturals
\* Two representative dashboard channels. The isolated lab has a synchronous
\* seek and therefore still refreshes unconditionally. Abstract the bridge
\* contract: each dirty channel is delivered at step, including instant writes.
VARIABLES pending, bridge, mirror, lab, labView, ready
vars == <<pending, bridge, mirror, lab, labView, ready>>
Channels == 1..2
Values == 0..2
Init ==
    /\ bridge = [i \in Channels |-> 0]
    /\ mirror = bridge /\ pending = bridge
    /\ lab = 0 /\ labView = 0 /\ ready = TRUE
Queue(i,x) ==
    /\ pending' = [pending EXCEPT ![i] = x]
    /\ UNCHANGED <<bridge, mirror, lab, labView, ready>>
Seek(x) ==
    /\ lab' = x /\ ready' = FALSE
    /\ UNCHANGED <<pending, bridge, mirror, labView>>
Step ==
    /\ bridge' = pending
    /\ mirror' = IF pending # bridge THEN pending ELSE mirror
    /\ labView' = lab /\ ready' = TRUE
    /\ UNCHANGED <<pending, lab>>
InitReset ==
    /\ bridge' = [i \in Channels |-> 0]
    /\ mirror' = bridge' /\ pending' = bridge'
    /\ lab' = 0 /\ labView' = 0 /\ ready' = TRUE
Next == Step \/ InitReset \/ (\E x \in Values : Seek(x) \/ (\E i \in Channels : Queue(i,x)))
Matches == mirror = bridge /\ (ready => labView = lab)
=============================================================================
