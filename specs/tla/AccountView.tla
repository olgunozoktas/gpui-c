------------------------ MODULE AccountView ------------------------
EXTENDS Naturals
VARIABLES view, outstanding, phase, applied
vars == <<view, outstanding, phase, applied>>

Init == /\ view = 1 /\ outstanding = {}
        /\ phase = "idle" /\ applied = 0
Submit == /\ phase # "pending"
          /\ outstanding' = outstanding \cup {view}
          /\ phase' = "pending" /\ applied' = 0
          /\ UNCHANGED view
Switch == /\ view < 4
          /\ view' = view + 1 /\ phase' = "idle" /\ applied' = 0
          /\ UNCHANGED outstanding
Complete(i) == /\ i \in outstanding
               /\ outstanding' = outstanding \ {i}
               /\ UNCHANGED view
               /\ IF i = view
                     THEN /\ phase' \in {"error", "success"} /\ applied' = i
                     ELSE UNCHANGED <<phase, applied>>
Next == Submit \/ Switch \/ (\E i \in outstanding : Complete(i))
CurrentOnly == applied = 0 \/ applied = view
Pending == (phase = "pending") <=> (view \in outstanding)
====================================================================
