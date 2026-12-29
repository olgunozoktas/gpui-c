------------------------------ MODULE TabKeys ------------------------------
EXTENDS Naturals

\* Two horizontal tablists with four stable local IDs each. A replacement
\* scene may reuse every ID once. Dispatch includes the resulting repaint.
\* Browser default actions, frame scheduling and physical input are omitted.
Groups == 1..2
Tabs == 1..4
Nav == {"Left", "Right", "Home", "End"}
Dead == 0
None == <<0, 0>>

VARIABLES generation, selected, stops, focus, pending
vars == <<generation, selected, stops, focus, pending>>
Live == {g \in Groups : generation[g] # Dead}

Init ==
    /\ generation = [g \in Groups |-> 1]
    /\ selected = [g \in Groups |-> 1]
    /\ stops = [g \in Groups |-> {1}]
    /\ focus = None
    /\ pending = [group |-> 0]

\* Explicit focus is allowed on a tab with tabindex -1.
Focus(g, i) ==
    /\ pending.group = 0
    /\ focus' = <<g, i>>
    /\ UNCHANGED <<generation, selected, stops, pending>>

Capture ==
    /\ pending.group = 0
    /\ focus # None
    /\ pending' \in [group : {focus[1]}, tab : {focus[2]},
                    scene : {generation[focus[1]]},
                    key : Nav \cup {"Other"}, modified : BOOLEAN]
    /\ UNCHANGED <<generation, selected, stops, focus>>

\* Invalidate the old DOM target even when the new selection is identical.
Remove(g, replacement) ==
    /\ replacement = Dead \/ (generation[g] = 1 /\ replacement = 2)
    /\ generation' = [generation EXCEPT ![g] = replacement]
    /\ selected' = [selected EXCEPT ![g] = IF replacement = Dead THEN 0 ELSE 1]
    /\ stops' = [stops EXCEPT ![g] = IF replacement = Dead THEN {} ELSE {1}]
    /\ focus' = IF focus[1] = g THEN None ELSE focus
    /\ UNCHANGED pending

Destination(i, key) ==
    CASE key = "Left" -> 1 + ((i + 2) % 4)
      [] key = "Right" -> 1 + (i % 4)
      [] key = "Home" -> 1
      [] key = "End" -> 4

Dispatch ==
    /\ pending.group # 0
    /\ pending' = [group |-> 0]
    /\ UNCHANGED generation
    /\ LET g == pending.group
       IN IF generation[g] = pending.scene /\ ~pending.modified /\ pending.key \in Nav
          THEN LET dest == Destination(pending.tab, pending.key)
               IN /\ selected' = [selected EXCEPT ![g] = dest]
                  /\ stops' = [stops EXCEPT ![g] = (@ \ {selected[g]}) \cup {dest}]
                  /\ focus' = <<g, dest>>
          ELSE UNCHANGED <<selected, stops, focus>>

Next ==
    \/ \E g \in Live : (\E i \in Tabs : Focus(g, i))
                      \/ (\E r \in {Dead, 2} : Remove(g, r))
    \/ Capture
    \/ Dispatch
    \/ Live = {} /\ UNCHANGED vars

Roving ==
    /\ focus \in {None} \cup (Live \X Tabs)
    /\ \A g \in Groups :
          IF g \in Live THEN selected[g] \in Tabs /\ stops[g] = {selected[g]}
                       ELSE selected[g] = 0 /\ stops[g] = {}

\* Independent boundary cases check the modular indexing and isolation.
CorrectDispatch ==
    [][ (pending.group # 0 /\ pending'.group = 0) =>
        LET g == pending.group
            i == pending.tab
        IN IF g \notin Live \/ pending.scene # generation[g] \/ pending.modified
              \/ pending.key = "Other"
           THEN UNCHANGED <<selected, stops, focus>>
           ELSE /\ \A h \in Groups \ {g} : selected'[h] = selected[h]
                /\ focus' = <<g, selected'[g]>>
                /\ selected'[g] =
                     CASE pending.key = "Left" -> IF i = 1 THEN 4 ELSE i - 1
                       [] pending.key = "Right" -> IF i = 4 THEN 1 ELSE i + 1
                       [] pending.key = "Home" -> 1
                       [] pending.key = "End" -> 4
      ]_vars
=============================================================================
