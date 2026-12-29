---------------------------- MODULE AgentControls ----------------------------
EXTENDS Naturals

\* Two scenes share a local widget ID. Frame publication and user requests
\* interleave. An old DOM node cannot submit a click after a scene change.
VARIABLES current, mounted, disabled, pending, last
vars == <<current, mounted, disabled, pending, last>>
Scenes == {1, 2}
Init == /\ current = 1 /\ mounted = 0 /\ disabled = FALSE
        /\ pending = 0 /\ last = <<0,0,FALSE>>
Switch == /\ current' = 3 - current
          /\ mounted' = 0 /\ pending' = 0
          /\ UNCHANGED <<disabled,last>>
SetDisabled == /\ disabled' = ~disabled
               /\ UNCHANGED <<current,mounted,pending,last>>
Request(source) ==
    /\ source = mounted /\ pending = 0 /\ ~disabled
    /\ pending' = source
    /\ UNCHANGED <<current,mounted,disabled,last>>
Paint == /\ mounted' = current
         /\ last' = IF pending # 0 /\ ~disabled THEN <<pending,current,disabled>> ELSE last
         /\ pending' = 0
         /\ UNCHANGED <<current,disabled>>
Next == Switch \/ SetDisabled \/ Paint \/ (\E s \in Scenes : Request(s))
Attached == mounted = 0 \/ mounted = current
Scoped == pending = 0 \/ pending = current
ValidClick == last[1] = last[2] /\ ~last[3]
=============================================================================
