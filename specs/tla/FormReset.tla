----------------------------- MODULE FormReset -----------------------------
EXTENDS Naturals

\* One reset captured by two nested hosts, one public bit (filled or checked).
\* The form starts inside both hosts. Leaving a host models removal or a move.
\* Owners are connected, still contain the field and retain its form association.
Hosts == {"outer", "inner"}
VARIABLES phase, live, defaultBit, published, binding, owners, pending, writer
vars == <<phase, live, defaultBit, published, binding, owners, pending, writer>>

Init ==
    /\ phase = "dispatch"
    /\ live \in BOOLEAN
    /\ defaultBit \in BOOLEAN
    /\ published = live
    /\ binding = [h \in Hosts |-> 1]
    /\ owners = Hosts
    /\ pending = Hosts
    /\ writer = "none"

\* Later listeners may cancel. Only after dispatch does the browser reset.
FinishDispatch ==
    /\ phase = "dispatch"
    /\ phase' \in {"canceled", "reset"}
    /\ live' = IF phase' = "reset" THEN defaultBit ELSE live
    /\ UNCHANGED <<defaultBit, published, binding, owners, pending, writer>>

\* A script can change a property silently or also trigger input/change.
Edit ==
    /\ live' = ~live
    /\ published' \in {published, live'}
    /\ UNCHANGED <<phase, defaultBit, binding, owners, pending, writer>>

Destroy(h) ==
    /\ binding[h] = 1
    /\ binding' = [binding EXCEPT ![h] = 0]
    /\ UNCHANGED <<phase, live, defaultBit, published, owners, pending, writer>>

Remount(h) ==
    /\ binding[h] = 0
    /\ binding' = [binding EXCEPT ![h] = 2]
    /\ published' = IF h \in owners THEN live ELSE published
    /\ UNCHANGED <<phase, live, defaultBit, owners, pending, writer>>

Move ==
    /\ owners' \in SUBSET Hosts
    /\ UNCHANGED <<phase, live, defaultBit, published, binding, pending, writer>>

\* One timer per reset. Publish through the first eligible captured binding.
Deliver ==
    /\ phase # "dispatch"
    /\ pending # {}
    /\ pending' = {}
    /\ writer' = CASE phase = "canceled" -> "none"
                 [] phase = "reset" /\ "inner" \in owners /\ binding["inner"] = 1 -> "inner"
                 [] OTHER -> IF "outer" \in owners /\ binding["outer"] = 1
                             THEN "outer" ELSE "none"
    /\ published' = IF writer' = "none" THEN published ELSE live
    /\ UNCHANGED <<phase, live, defaultBit, binding, owners>>

Next ==
    \/ FinishDispatch
    \/ Deliver
    \/ /\ pending # {}
       /\ (Edit \/ Move \/ (\E h \in Hosts : Destroy(h) \/ Remount(h)))
    \/ /\ pending = {}
       /\ UNCHANGED vars

Spec == Init /\ [][Next]_vars /\ WF_vars(FinishDispatch) /\ WF_vars(Deliver)

DeliveryContract ==
    [][(pending # {} /\ pending' = {}) =>
       LET eligible == {h \in owners : binding[h] = 1}
       IN /\ UNCHANGED live
          /\ IF phase = "reset" /\ eligible # {}
             THEN writer' \in eligible /\ published' = live
             ELSE writer' = "none" /\ UNCHANGED published]_vars

RemountContract ==
    [][\A h \in owners : (binding[h] = 0 /\ binding'[h] = 2) => published' = live]_vars

Drained == <>(pending = {})
=============================================================================
