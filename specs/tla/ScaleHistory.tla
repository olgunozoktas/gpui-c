---------------------------- MODULE ScaleHistory ----------------------------
EXTENDS Naturals

\* One intact scale. Values stand for whole valid selections (a star or
\* an ordered pair of thumbs). One traversal, one optional replacement.
\* "off" assumes the browser honors autocomplete=off on a fresh document.
\* "cache" retains the live document. "read" explores an alternative
\* strategy for browsers that restore native fields before or just after
\* pageshow: defer a live read until traversal finishes. Browser tests
\* must establish which assumptions hold for the shipped controls.
Values == 1..3
Default == 1
Dead == 0
VARIABLES mode, saved, phase, owner, native, display, agent, job, notified
vars == <<mode, saved, phase, owner, native, display, agent, job, notified>>

Mount(v) ==
    /\ native' = v
    /\ display' = v
    /\ agent' = v

Init ==
    /\ mode \in {"off", "cache", "read"}
    /\ saved \in Values
    /\ phase = "beforeShow"
    /\ owner = 1
    /\ native = IF mode = "cache" THEN saved ELSE Default
    /\ display = native /\ agent = native
    /\ job = Dead
    /\ notified = FALSE

\* A silent field write changes neither the rendered label nor metadata.
RestoreEarly ==
    /\ phase = "beforeShow" /\ mode = "read"
    /\ phase' = "restored"
    /\ native' = saved
    /\ UNCHANGED <<mode, saved, owner, display, agent, job, notified>>

PageShow ==
    /\ phase \in {"beforeShow", "restored"}
    /\ phase' = IF phase = "restored" THEN "shownEarly" ELSE "show"
    /\ job' = IF mode = "read" THEN owner ELSE Dead
    /\ UNCHANGED <<mode, saved, owner, native, display, agent, notified>>

\* The browser may also skip restoration. A task cannot run mid-traversal.
Finish ==
    /\ phase \in {"show", "shownEarly"}
    /\ phase' = "done"
    /\ native' \in (IF mode = "read" /\ phase = "show" THEN {native, saved} ELSE {native})
    /\ UNCHANGED <<mode, saved, owner, display, agent, job, notified>>

\* Successful reset is atomic here. Native reset ordering and cancellation
\* are separate concerns covered by Rating and RangeOwner.
Change(v) ==
    /\ phase = "done" /\ owner # Dead
    /\ Mount(v)
    /\ UNCHANGED <<mode, saved, phase, owner, job>>

Reset == Change(Default) /\ UNCHANGED notified
Edit(v) == Change(v) /\ notified' = IF v # display THEN ~notified ELSE notified

Teardown ==
    /\ phase = "done" /\ owner # Dead
    /\ owner' \in (IF owner = 1 THEN {Dead, 2} ELSE {Dead})
    /\ IF owner' = Dead THEN UNCHANGED <<native, display, agent>>
       ELSE Mount(Default)
    /\ UNCHANGED <<mode, saved, phase, job, notified>>

Deliver ==
    /\ phase = "done" /\ job # Dead
    /\ job' = Dead
    /\ IF job = owner THEN display' = native /\ agent' = native
       ELSE UNCHANGED <<display, agent>>
    /\ UNCHANGED <<mode, saved, phase, owner, native, notified>>

Next ==
    \/ RestoreEarly \/ PageShow \/ Finish \/ Deliver \/ Teardown
    \/ Reset
    \/ \E v \in Values : Edit(v)
    \/ phase = "done" /\ owner = Dead /\ job = Dead /\ UNCHANGED vars

Spec == Init /\ [][Next]_vars /\ WF_vars(PageShow) /\ WF_vars(Finish) /\ WF_vars(Deliver)

Consistent ==
    /\ display = agent
    /\ (owner # Dead /\ phase = "done" /\ job # owner => display = native)
    /\ (mode # "read" => job = Dead /\ native = display)
    /\ (phase # "done" => display = IF mode = "cache" THEN saved ELSE Default)

Silent ==
    /\ (Reset \/ Teardown \/ phase # "done" => UNCHANGED notified)
    /\ (job # Dead /\ job' = Dead =>
           /\ UNCHANGED <<native, notified>>
           /\ IF job = owner THEN display' = native /\ agent' = native
              ELSE UNCHANGED <<display, agent>>)

Safety == [][Silent]_vars
Settles == <>(phase = "done" /\ job = Dead)
=============================================================================
