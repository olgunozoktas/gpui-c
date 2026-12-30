--------------------------- MODULE IosAccount ---------------------------
EXTENDS Naturals

\* Serialized callbacks for one portable account view. Size includes scale.
\* The two private bits represent whole valid entries reached by inserting
\* a chunk, or made invalid by deleting its final character. AccountEdits
\* covers scalar and capacity checks. No UIKit delivery, pixels, or IME.
Email == 8301
Password == 8302
Submit == 8303
Fields == {Email, Password}
Controls == Fields \cup {Submit}
Targets == Controls \cup {0, 8304}
Keys == {"insert", "delete", "return"}

VARIABLES active, painted, snapshot, focus, valid, dispatched, validated, tick
view == <<active, painted, snapshot>>
form == <<focus, valid, dispatched, validated>>
vars == <<view, form, tick>>
Ready == active /\ snapshot # {}

Init ==
    /\ active = FALSE /\ painted = FALSE /\ snapshot = {}
    /\ focus = 0 /\ valid = {}
    /\ dispatched = FALSE /\ validated = FALSE /\ tick = FALSE

\* Invalidation forgets the paint even when bounds and control IDs are
\* reused. Keeping focus models a late keyboard callback to the same ID.
Reset(e) ==
    /\ active' = IF e = "resize" THEN active ELSE e = "resume"
    /\ painted' = FALSE /\ snapshot' = {}
    /\ UNCHANGED form

Paint ==
    /\ active /\ painted' = TRUE /\ snapshot' = {}
    /\ focus' = IF focus = 0 THEN Email ELSE focus
    /\ UNCHANGED <<active, valid, dispatched, validated>>

\* Project only the three interactive controls. Incomplete publication
\* leaves the adapter unavailable. A stale publish cannot restore a reset.
Publish(complete) ==
    /\ snapshot' = IF painted /\ complete
                    THEN {[id |-> i, label |-> CASE i = Email -> "Email address"
                                                 [] i = Password -> "Password"
                                                 [] OTHER -> "Sign in",
                           value |-> 0] : i \in Controls}
                    ELSE {}
    /\ UNCHANGED <<active, painted, form>>

Focus(i) ==
    /\ Ready /\ focus' = i
    /\ UNCHANGED <<view, valid, dispatched, validated>>

Validate ==
    /\ validated' = ~validated
    /\ focus' = CASE Email \notin valid -> Email
                  [] Password \notin valid -> Password
                  [] OTHER -> Submit
    /\ valid' = IF valid = Fields THEN {Email} ELSE valid

Input(key, id) ==
    /\ UNCHANGED view
    /\ IF Ready /\ id \in Fields /\ id = focus
       THEN /\ dispatched' = ~dispatched
            /\ CASE key # "return" ->
                      /\ UNCHANGED <<focus, validated>>
                      /\ valid' = IF key = "insert" THEN valid \cup {id} ELSE valid \ {id}
                 [] id = Email /\ key = "return" ->
                      /\ focus' = Password /\ UNCHANGED <<valid, validated>>
                 [] OTHER -> Validate
       ELSE UNCHANGED form

\* Toggle tick so the action check also sees rejected and repeated inputs.
Changes == {"resize", "suspend", "resume"}
Step ==
    \/ \E e \in Changes : Reset(e)
    \/ Paint \/ (\E complete \in BOOLEAN : Publish(complete))
    \/ \E i \in Controls : Focus(i)
    \/ \E k \in Keys, i \in Targets : Input(k,i)
Next == Step /\ tick' = ~tick

Published ==
    /\ painted => active
    /\ snapshot # {} => painted
    /\ valid \subseteq Fields
    /\ focus \in Controls \cup {0}
    /\ Ready => snapshot = {[id |-> 8301, label |-> "Email address", value |-> 0],
                             [id |-> 8302, label |-> "Password", value |-> 0],
                             [id |-> 8303, label |-> "Sign in", value |-> 0]}

Check ==
    /\ (\E e \in Changes : Reset(e)) => (~Ready' /\ ~painted' /\ snapshot' = {})
    /\ (~Ready /\ Ready') => Publish(TRUE)
    /\ \A ok \in BOOLEAN : Publish(ok) => (Ready' = (active /\ painted /\ ok))
    /\ \A k \in Keys, i \in Targets : Input(k,i) =>
          IF ~active \/ ~painted \/ snapshot = {} \/ focus \notin Fields \/ focus # i
          THEN UNCHANGED form
          ELSE /\ dispatched' # dispatched
               /\ (validated' # validated) = (k = "return" /\ focus = Password)
               /\ IF k # "return"
                  THEN /\ UNCHANGED focus
                       /\ valid' \ {i} = valid \ {i}
                       /\ (i \in valid') = (k = "insert")
                  ELSE IF focus = Email THEN focus' = Password /\ UNCHANGED valid
                  ELSE IF valid = Fields THEN focus' = Submit /\ Password \notin valid'
                       ELSE focus' \in Fields \ valid /\ UNCHANGED valid

Safety == [][Check]_vars
=============================================================================
