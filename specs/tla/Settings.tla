------------------------------- MODULE Settings -------------------------------
\* One pane, two successive mounts. A draft abstracts the whole form as
\* either of two valid snapshots or 0 (missing required name). A callback
\* settles at most once, in any order, including while the pane is hidden.
EXTENDS Naturals

VARIABLES generation, mounted, visible, baseline, draft, phase, pending
form == <<baseline, draft, phase>>
vars == <<generation, mounted, visible, form, pending>>
Valid == {1, 2}
Busy == phase = "saving"
Editable == mounted /\ visible /\ ~Busy

Fresh ==
    /\ mounted = TRUE /\ visible = TRUE
    /\ baseline = 1 /\ draft = baseline /\ phase = "clean"

Init == generation = 1 /\ Fresh /\ pending = {}

Edit ==
    /\ Editable
    /\ draft' \in 0..2
    /\ phase' = IF draft' = baseline THEN "clean" ELSE "dirty"
    /\ UNCHANGED <<generation, mounted, visible, baseline, pending>>

Discard ==
    /\ Editable /\ draft # baseline
    /\ draft' = baseline /\ phase' = "clean"
    /\ UNCHANGED <<generation, mounted, visible, baseline, pending>>

Submit ==
    /\ Editable /\ draft # baseline
    /\ IF draft = 0
          THEN /\ phase' = "invalid" /\ UNCHANGED pending
          ELSE /\ phase' = "saving"
               /\ pending' = pending \cup {<<generation, draft>>}
    /\ UNCHANGED <<generation, mounted, visible, baseline, draft>>

Complete(request) ==
    /\ pending' = pending \ {request}
    /\ IF mounted /\ request[1] = generation
          THEN /\ phase' \in {"saved", "rejected"}
               /\ baseline' = IF phase' = "saved" THEN request[2] ELSE baseline
               /\ UNCHANGED draft
          ELSE UNCHANGED form
    /\ UNCHANGED <<generation, mounted, visible>>

SwitchView ==
    /\ mounted /\ visible' = ~visible
    /\ UNCHANGED <<generation, mounted, form, pending>>

Destroy ==
    /\ mounted /\ mounted' = FALSE /\ visible' = FALSE
    /\ UNCHANGED <<generation, form, pending>>

Remount ==
    /\ ~mounted /\ generation = 1
    /\ generation' = 2 /\ mounted' = TRUE /\ visible' = TRUE
    /\ baseline' = 1 /\ draft' = 1 /\ phase' = "clean" /\ UNCHANGED pending

Next ==
    Edit \/ Discard \/ Submit \/ SwitchView \/ Destroy \/ Remount
    \/ (\E r \in pending : Complete(r))
    \/ (~mounted /\ generation = 2 /\ pending = {} /\ UNCHANGED vars)

Consistent ==
    /\ baseline \in Valid
    /\ (draft = baseline) <=> (phase \in {"clean", "saved"})
    /\ phase = "invalid" => draft = 0
    /\ phase = "rejected" => draft \in Valid

CurrentRequest ==
    /\ mounted => {r \in pending : r[1] = generation} =
        (IF Busy THEN {<<generation, draft>>} ELSE {})
    /\ pending \subseteq ((1..generation) \X Valid)

\* Within a generation only a live save completion can end a save or
\* advance the baseline. Retired callbacks cannot change the form.
Safety ==
    [][ /\ (\E r \in pending : r \notin pending' /\ (~mounted \/ r[1] # generation))
             => UNCHANGED form
        /\ (mounted /\ Busy)
             => UNCHANGED draft /\ (Busy' \/ phase' \in {"saved", "rejected"})
        /\ (generation' = generation /\ baseline' # baseline)
             => (mounted /\ Busy /\ phase' = "saved" /\ baseline' = draft)
        /\ (mounted /\ mounted' /\ visible # visible') => UNCHANGED form
      ]_vars
===============================================================================
