----------------------- MODULE AccountVisibility -----------------------
EXTENDS Naturals

\* One account, up to three successive renders (login, recovery, login).
\* Render identity distinguishes callbacks even when login IDs are reused.
\* Steps end before any MutationObserver delivery. Ignore focus, field
\* contents and validation details. Blocked clicks and duplicate submits
\* stutter. A pending callback need never settle.
VARIABLES view, phase, outstanding, visible, disabled, published
control == <<visible, disabled, published>>
current == <<view, phase, control>>
vars == <<current, outstanding>>
Login(v) == v \in {1, 3}
RevealState(show, busy) == [pressed |-> show, disabled |-> busy]

Init ==
    /\ view \in {1, 2}
    /\ phase = "idle"
    /\ outstanding = {}
    /\ visible = FALSE
    /\ disabled = FALSE
    /\ published = IF Login(view) THEN RevealState(FALSE, FALSE) ELSE "absent"

\* setVisible and update both publish synchronously on the current view.
Refresh ==
    published' = IF Login(view') THEN RevealState(visible', disabled') ELSE "absent"

Toggle ==
    /\ Login(view) /\ ~disabled
    /\ visible' = ~visible
    /\ UNCHANGED <<view, phase, outstanding, disabled>>
    /\ Refresh

Submit(valid) ==
    /\ view # 0 /\ phase # "pending"
    /\ UNCHANGED view
    /\ visible' = FALSE
    /\ phase' = IF valid THEN "pending" ELSE "invalid"
    /\ disabled' = (Login(view) /\ valid)
    /\ outstanding' = IF valid THEN outstanding \cup {view} ELSE outstanding
    /\ Refresh

Complete(i) ==
    /\ outstanding' = outstanding \ {i}
    /\ IF i = view
          THEN /\ phase' \in {"error", "success"}
               /\ UNCHANGED <<view, visible>>
               /\ disabled' = FALSE
               /\ Refresh
          ELSE UNCHANGED current

Replace ==
    /\ view # 0
    /\ view' \in {0, view + 1} \cap (0..3)
    /\ phase' = "idle"
    /\ visible' = FALSE
    /\ disabled' = FALSE
    /\ UNCHANGED outstanding
    /\ Refresh

Next == Toggle \/ Replace \/ (\E valid \in BOOLEAN : Submit(valid))
        \/ (\E i \in outstanding : Complete(i))
        \/ (view = 0 /\ UNCHANGED vars)

Busy == (phase = "pending") <=> (view \in outstanding)
Locked == disabled = (Login(view) /\ phase = "pending")
Masked == visible => (Login(view) /\ phase # "pending")
Synchronized ==
    published = IF Login(view) THEN RevealState(visible, disabled) ELSE "absent"

\* A fresh toggle after rejection, validation failure or success is allowed.
\* Check masking at the transition, not for the entire resulting phase.
SafeStep ==
    /\ (view' # view \/ phase' # phase \/ Submit(FALSE)) => ~visible'
    /\ (\E i \in outstanding \ {view} : i \notin outstanding') => UNCHANGED current
Safety == [][SafeStep]_vars
========================================================================
