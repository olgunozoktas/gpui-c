--------------------------- MODULE AccordionKeys ---------------------------
EXTENDS Naturals

\* Scene 107. Two instances reuse local button IDs. One captured activation
\* can outlive its scene. Multiple dispatches may precede one presentation.
\* Abstracts native clicks and agent commands, omitting browser key synthesis,
\* focus, clipping, horizontal layout and the timing of frame callbacks.
Instances == 1..2
Headers == {1020, 1021}
DefaultOpen == {1020}
Idle == [owner |-> 0]
Dead == 0

VARIABLES scene, expanded, queued, frame, input
vars == <<scene, expanded, queued, frame, input>>
Live == {g \in Instances : scene[g] # Dead}

Paint(s) ==
    [visible |-> s, top |-> <<98, 98 + (IF 1020 \in s THEN 84 ELSE 48)>>]

Init ==
    /\ scene = [g \in Instances |-> 1]
    /\ expanded = [g \in Instances |-> DefaultOpen]
    /\ queued = {}
    /\ frame = [g \in Instances |-> Paint(DefaultOpen)]
    /\ input = Idle

Capture(g) ==
    /\ input = Idle
    /\ input' \in [owner : {g}, generation : {scene[g]}, id : Headers,
                  action : {"toggle", "open", "close"}]
    /\ UNCHANGED <<scene, expanded, queued, frame>>

Edit(g, s) ==
    /\ expanded' = [expanded EXCEPT ![g] = s]
    /\ queued' = IF expanded[g] = s THEN queued ELSE queued \cup {g}
    /\ UNCHANGED <<scene, frame>>

Dispatch ==
    /\ input # Idle
    /\ input' = Idle
    /\ LET g == input.owner
           i == input.id
       IN IF scene[g] = input.generation
          THEN LET add == input.action = "open" \/
                          (input.action = "toggle" /\ i \notin expanded[g])
               IN Edit(g, IF add THEN expanded[g] \cup {i} ELSE expanded[g] \ {i})
          ELSE UNCHANGED <<scene, expanded, queued, frame>>

Reset(g) ==
    /\ Edit(g, DefaultOpen)
    /\ UNCHANGED input

Present(g) ==
    /\ queued' = queued \ {g}
    /\ frame' = [frame EXCEPT ![g] = Paint(expanded[g])]
    /\ UNCHANGED <<scene, expanded, input>>

\* Replacement includes the initial paint. An old event can still arrive.
Remove(g, next) ==
    /\ next = Dead \/ (scene[g] = 1 /\ next = 2)
    /\ scene' = [scene EXCEPT ![g] = next]
    /\ expanded' = [expanded EXCEPT ![g] = IF next = Dead THEN {} ELSE DefaultOpen]
    /\ queued' = queued \ {g}
    /\ frame' = [frame EXCEPT ![g] = IF next = Dead THEN Dead ELSE Paint(DefaultOpen)]
    /\ UNCHANGED input

Next ==
    \/ \E g \in Live : Capture(g) \/ Reset(g) \/ (\E n \in {Dead, 2} : Remove(g, n))
    \/ Dispatch
    \/ \E g \in queued : Present(g)
    \/ Live = {} /\ UNCHANGED vars

Presentation ==
    /\ queued \subseteq Live
    /\ \A g \in Instances :
          IF g \notin Live THEN frame[g] = Dead /\ expanded[g] = {}
          ELSE /\ expanded[g] \subseteq Headers
               /\ (g \notin queued => frame[g].visible = expanded[g])
               /\ frame[g].top = <<98, IF 1020 \in frame[g].visible THEN 182 ELSE 146>>

CorrectDispatch ==
    [][ (input # Idle /\ input' = Idle) =>
        LET g == input.owner
            i == input.id
        IN IF g \notin Live \/ scene[g] # input.generation
           THEN UNCHANGED <<scene, expanded, queued, frame>>
           ELSE /\ \A h \in Instances \ {g} : expanded'[h] = expanded[h]
                /\ queued' \ {g} = queued \ {g}
                /\ (g \in queued') = (g \in queued \/ expanded'[g] # expanded[g])
                /\ expanded'[g] \ {i} = expanded[g] \ {i}
                /\ (i \in expanded'[g]) =
                     CASE input.action = "toggle" -> i \notin expanded[g]
                       [] input.action = "open" -> TRUE
                       [] input.action = "close" -> FALSE
      ]_vars

\* A reset restores both defaults even if a previous edit awaits paint.
CorrectReset ==
    [][ \A g \in Live : Reset(g) =>
           /\ expanded'[g] = {1020}
           /\ \A h \in Instances \ {g} : expanded'[h] = expanded[h]
      ]_vars
=============================================================================
