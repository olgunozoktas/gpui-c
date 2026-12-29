----------------------------- MODULE DialogKeys -----------------------------
EXTENDS Integers

\* Scene 108, two mounts in one document. Bound each mount to two openings
\* and allow one captured button activation to survive any transition.
\* A mounted opener remains eligible on close. Disposal also represents
\* leaving the scene. Excludes rendering, event synthesis and host callbacks.
Instances == 1..2
Opener == 1030
Cancel == 1032
Archive == 1033
Actions == {Cancel, Archive}
None == 0
Outside == <<None, None>>
Idle == [owner |-> None]

VARIABLES live, generation, modal, focus, pending
state == <<live, generation, modal, focus>>
vars == <<state, pending>>

Init ==
    /\ live = Instances
    /\ generation = [g \in Instances |-> 0]
    /\ modal = None
    /\ focus = Outside
    /\ pending = Idle

Available(g) ==
    IF g \notin live THEN {}
    ELSE IF modal = None THEN {Opener}
    ELSE IF modal = g THEN Actions ELSE {}

ChangeFocus(target) ==
    /\ focus' = target
    /\ UNCHANGED <<live, generation, modal, pending>>

Open(g) ==
    /\ generation[g] < 2
    /\ generation' = [generation EXCEPT ![g] = @ + 1]
    /\ modal' = g
    /\ focus' = <<g, Cancel>>
    /\ UNCHANGED live

Close(g) ==
    /\ modal' = None
    /\ focus' = <<g, Opener>>
    /\ UNCHANGED <<live, generation>>

Activate(g, id) ==
    /\ id \in Available(g)
    /\ IF id = Opener THEN Open(g) ELSE Close(g)

Capture(g) ==
    /\ pending = Idle
    /\ modal = g \/ generation[g] < 2
    /\ pending' \in [owner : {g}, id : Available(g), epoch : {generation[g]}]
    /\ UNCHANGED state

Dispatch ==
    /\ pending # Idle
    /\ pending' = Idle
    /\ LET g == pending.owner
       IN IF pending.epoch = generation[g] /\ pending.id \in Available(g)
          THEN Activate(g, pending.id)
          ELSE UNCHANGED state

Tab(direction) ==
    /\ modal # None
    /\ ChangeFocus(<<modal, Cancel + ((focus[2] - Cancel + direction) % 2)>>)

Escape ==
    /\ modal # None
    /\ Close(modal)
    /\ UNCHANGED pending

Reset(g) ==
    /\ IF modal = g THEN Close(g) ELSE UNCHANGED state
    /\ UNCHANGED pending

Dispose(g) ==
    /\ live' = live \ {g}
    /\ modal' = IF modal = g THEN None ELSE modal
    /\ focus' = IF focus[1] = g THEN Outside ELSE focus
    /\ UNCHANGED <<generation, pending>>

Next ==
    \/ \E g \in live :
         \/ Capture(g) \/ Reset(g) \/ Dispose(g)
         \/ \E id \in Available(g) :
              ChangeFocus(<<g, id>>) \/ (Activate(g, id) /\ UNCHANGED pending)
    \/ Dispatch
    \/ Tab(1) \/ Tab(-1) \/ Escape
    \/ modal = None /\ ChangeFocus(Outside)

Containment ==
    IF modal = None THEN focus \in {Outside} \cup (live \X {Opener})
    ELSE modal \in live /\ focus \in ({modal} \X Actions)

Lifecycle ==
    [][ /\ (modal = None /\ modal' # None => focus' = <<modal', Cancel>>)
        /\ (modal # None /\ modal' # modal =>
              /\ modal' = None
              /\ focus' = IF modal \in live' THEN <<modal, Opener>> ELSE Outside)
        /\ (Escape => modal' = None)
        /\ (Tab(1) \/ Tab(-1) =>
              /\ modal' = modal
              /\ focus'[2] = IF focus[2] = Cancel THEN Archive ELSE Cancel)
        /\ \A g \in live : Reset(g) \/ Dispose(g) =>
              /\ modal' # g
              /\ (focus[1] # g => UNCHANGED <<focus, modal>>)
      ]_vars

CorrectDispatch ==
    [][ (pending # Idle /\ pending' = Idle) =>
          LET g == pending.owner
              opening == pending.id = Opener
          IN IF g \notin live \/ pending.epoch # generation[g] \/
                modal # (IF opening THEN None ELSE g)
             THEN UNCHANGED state
             ELSE modal' = (IF opening THEN g ELSE None)
      ]_vars
=============================================================================
