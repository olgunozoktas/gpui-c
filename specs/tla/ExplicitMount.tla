------------------------- MODULE ExplicitMount -------------------------
EXTENDS Naturals, Sequences

\* One mount through first presentation and disposal. Numeric zero still
\* selects a scene. Abstract other valid IDs to 1 and a later time to 1.
\* Model successful paints and failures at host boundaries, excluding
\* allocator internals, frame contents, callbacks and later animation.
VARIABLES available, request, phase, live, clock, scene, draws
vars == <<available, request, phase, live, clock, scene, draws>>
DefaultRequest == 2
Numeric == request # DefaultRequest
\* Scene 5 reads statistics from the preceding gallery paint.
UseSceneExport == Numeric /\ available
Direct == UseSceneExport /\ request # 5
Target == IF Numeric THEN request ELSE 0
Initial == IF Direct THEN <<>> ELSE <<0>>

Init ==
    /\ available \in BOOLEAN /\ request \in {DefaultRequest, 0, 1, 5}
    /\ phase = "start" /\ live = 0 /\ clock = "unset"
    /\ scene = 0 /\ draws = <<>>

\* Split gpui_web_create_scene into priming and selection. Legacy create
\* returns a painted gallery before optional host-side selection.
Create ==
    /\ phase = "start"
    /\ phase' = IF UseSceneExport THEN "primed" ELSE "created"
    /\ live' = live + 1 /\ clock' = 0
    /\ draws' = IF phase' = "created" \/ request = 5 THEN Append(draws, scene) ELSE draws
    /\ UNCHANGED <<available, request, scene>>

Select ==
    /\ phase \in {"primed", "created"} /\ Numeric
    /\ phase' = "selected" /\ scene' = request
    /\ UNCHANGED <<available, request, live, clock, draws>>

Step ==
    /\ phase = "selected" \/ (phase = "created" /\ ~Numeric)
    /\ phase' = "stepped" /\ clock' \in 0..1
    /\ draws' = IF phase = "selected" THEN Append(draws, scene) ELSE draws
    /\ UNCHANGED <<available, request, live, scene>>

Present ==
    /\ phase = "stepped" /\ phase' = "shown"
    /\ UNCHANGED <<available, request, live, clock, scene, draws>>

\* Creation may return zero. Once a handle is returned, a setup exception,
\* failed first step or presentation error takes the same release as dispose.
Finish ==
    /\ phase \in {"start", "created", "selected", "stepped", "shown"}
    /\ phase' = "done"
    /\ live' = IF phase = "start" THEN live ELSE live - 1
    /\ UNCHANGED <<available, request, clock, scene, draws>>

Next == Create \/ Select \/ Step \/ Present \/ Finish
        \/ (phase = "done" /\ UNCHANGED vars)

Priming ==
    /\ phase = "primed" => UseSceneExport
    /\ phase = "created" => ~UseSceneExport
    /\ phase \in {"primed", "created", "selected"} =>
        clock = 0 /\ draws = Initial

FirstFrame ==
    /\ Len(draws) <= (IF Numeric /\ ~Direct THEN 2 ELSE 1)
    /\ phase \in {"stepped", "shown"} =>
        /\ scene = Target
        /\ draws = (IF Numeric THEN Append(Initial, Target) ELSE <<0>>)

Ownership == live = (IF phase \in {"start", "done"} THEN 0 ELSE 1)
Spec == Init /\ [][Next]_vars /\ WF_vars(Next)
PresentationOrder == [][phase' = "shown" => phase = "stepped"]_vars
Cleanup == <>(phase = "done" /\ live = 0)
=========================================================================
