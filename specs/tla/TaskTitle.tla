----------------------------- MODULE TaskTitle -----------------------------
\* One editor. Values represent trimmed UTF-16 lengths at the boundaries.
\* Zero saved length means no previous task. Browser input normalization,
\* focus callbacks, key allocation and DOM publication are outside the model.
EXTENDS Naturals

Lengths == {0, 1, 120, 121}
Problem(n) == IF n = 0 THEN "required"
              ELSE IF n > 120 THEN "too-long" ELSE "none"

VARIABLES saved, editing, draft, code, hidden, linked, action
vars == <<saved, editing, draft, code, hidden, linked, action>>

Init ==
    /\ saved = 0 /\ editing = FALSE /\ draft = 0
    /\ code = "none" /\ hidden = TRUE /\ linked = FALSE
    /\ action = "init"

Feedback(reason) ==
    /\ code' = reason
    /\ hidden' = (reason = "none")
    /\ linked' = (reason # "none")

Begin ==
    /\ ~editing /\ action' = "begin"
    /\ editing' = TRUE /\ draft' = saved
    /\ UNCHANGED <<saved, code, hidden, linked>>

Input ==
    /\ editing /\ action' = "input"
    /\ draft' \in Lengths
    /\ IF hidden THEN UNCHANGED <<code, hidden, linked>>
       ELSE Feedback(Problem(draft'))
    /\ UNCHANGED <<editing, saved>>

Close ==
    /\ editing' = FALSE /\ draft' = 0
    /\ Feedback("none")

Save ==
    /\ editing /\ action' = "save"
    /\ IF Problem(draft) = "none"
       THEN /\ saved' = draft /\ Close
       ELSE /\ UNCHANGED <<saved, editing, draft>>
            /\ Feedback(Problem(draft))

Cancel ==
    /\ editing /\ action' = "cancel"
    /\ UNCHANGED saved /\ Close

Next == Begin \/ Input \/ Save \/ Cancel

Consistent ==
    /\ saved \in {0, 1, 120}
    /\ draft \in Lengths
    /\ ~editing => (hidden /\ draft = 0)
    /\ hidden = (code = "none")
    /\ linked = ~hidden
    /\ ~hidden => code = Problem(draft)

\* Check when validation is active independently of the feedback helper.
Transitions ==
    [][ /\ action' # "save" => UNCHANGED saved
        /\ action' \in {"begin", "cancel"} => hidden'
        /\ action' = "cancel" => ~editing'
        /\ action' = "input" =>
            (hidden' = (hidden \/ draft' \in 1..120))
        /\ action' = "save" =>
            IF draft \in 1..120
            THEN ~editing' /\ saved' = draft
            ELSE ~hidden' /\ UNCHANGED <<editing, draft, saved>>
      ]_vars
=============================================================================
