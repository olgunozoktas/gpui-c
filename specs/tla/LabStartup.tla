--------------------------- MODULE LabStartup ---------------------------
EXTENDS Naturals

\* Performance page startup only. The first selection includes deep links.
Tabs == {"desktop", "cpu", "web", "agents", "kit", "live"}
Deps == {"wasm", "controls"}
VARIABLES tab, visited, starts, status, ready

Init ==
    /\ tab = "none"
    /\ visited = FALSE
    /\ starts = 0
    /\ status = [d \in Deps |-> "idle"]
    /\ ready = 0

Select(t) ==
    /\ tab' = t
    /\ visited' = (visited \/ t = "live")
    /\ IF t = "live" /\ starts = 0
       THEN /\ starts' = starts + 1
            /\ status' = [d \in Deps |-> "pending"]
       ELSE UNCHANGED <<starts, status>>
    /\ UNCHANGED ready

\* Either promise can settle even after the other rejects or the tab hides.
Finish(d, result) ==
    /\ status[d] = "pending"
    /\ status' = [status EXCEPT ![d] = result]
    /\ ready' = IF result = "ok" /\ (\A other \in Deps \ {d} : status[other] = "ok")
                THEN ready + 1 ELSE ready
    /\ UNCHANGED <<tab, visited, starts>>

Reload ==
    /\ tab' = "none"
    /\ visited' = FALSE
    /\ starts' = 0
    /\ status' = [d \in Deps |-> "idle"]
    /\ ready' = 0
Next ==
    \/ \E t \in Tabs : Select(t)
    \/ \E d \in Deps, result \in {"ok", "error"} : Finish(d, result)
    \/ Reload

LazyOnce ==
    /\ starts = IF visited THEN 1 ELSE 0
    /\ \A d \in Deps : (status[d] # "idle") = visited

ReadyOnce ==
    ready = IF \A d \in Deps : status[d] = "ok" THEN 1 ELSE 0
=========================================================================
