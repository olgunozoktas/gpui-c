--------------------------- MODULE AccountEdit ---------------------------
\* One mounted form. Steps end before MutationObserver delivery.
\* Classify inputs by validation outcome only. An edit can leave that
\* class unchanged. Reset represents completed delivery, not its scheduling.
\* FormReset and AccountVisibility cover ordering and view lifetime.
VARIABLES fields, draft, validation, published, status, feedback
vars == <<fields, draft, validation, published, status, feedback>>

Classes(f) == IF f = "email" THEN {"missing", "mismatch", "valid"}
              ELSE {"missing", "valid"}
Invalid(v) == v \in {"missing", "mismatch"}
Errors(results) == {f \in fields : Invalid(results[f])}
Control(d, v) ==
    [filled |-> d # "missing",
     invalid |-> IF v = "unset" THEN "absent" ELSE Invalid(v)]

Empty == [f \in fields |-> "missing"]
Unchecked == [f \in fields |-> "unset"]
Snapshot(d, results) == [f \in fields |-> Control(d[f], results[f])]

Init ==
    /\ fields \in {{"email"}, {"email", "password"}}
    /\ draft = Empty
    /\ validation = Unchecked
    /\ published = Snapshot(draft, validation)
    /\ status = "idle"
    /\ feedback = "none"

Update(next) ==
    /\ status' = next
    /\ feedback' = IF next \in {"idle", "invalid"} THEN "none" ELSE next
    /\ published' = Snapshot(draft', validation')

Edit(f, value) ==
    /\ status # "pending"
    /\ draft' = [draft EXCEPT ![f] = value]
    \* Only revalidate a field with an outstanding error.
    /\ validation' = IF Invalid(validation[f])
                     THEN [validation EXCEPT ![f] = value] ELSE validation
    /\ LET next == IF Errors(validation') = {} THEN "idle" ELSE "invalid"
           \* The capture listener runs before the field's input listener.
           captured == [published EXCEPT ![f] = Control(value, validation[f])]
       IN IF next # status
          THEN Update(next)
          ELSE /\ UNCHANGED <<status, feedback>>
               /\ published' = IF Invalid(validation[f]) # Invalid(validation'[f])
                               THEN [captured EXCEPT ![f] = Control(value, validation'[f])]
                               ELSE captured

Submit ==
    /\ status # "pending"
    /\ UNCHANGED draft
    /\ validation' = draft
    /\ Update(IF Errors(validation') = {} THEN "pending" ELSE "invalid")

Complete(result) ==
    /\ status = "pending"
    /\ draft' = IF result = "success" THEN Empty ELSE draft
    /\ UNCHANGED validation
    /\ Update(result)

Reset ==
    /\ status # "pending"
    /\ draft' = Empty
    /\ validation' = Unchecked
    /\ Update("idle")

Next ==
    /\ UNCHANGED fields
    /\ \/ \E f \in fields : \E v \in Classes(f) : Edit(f, v)
       \/ Submit
       \/ \E result \in {"success", "error"} : Complete(result)
       \/ Reset

Synchronized == published = Snapshot(draft, validation)
CurrentErrors == \A f \in Errors(validation) : validation[f] = draft[f]
FormState ==
    /\ (status = "invalid") <=> (Errors(validation) # {})
    /\ feedback = IF status \in {"pending", "error", "success"} THEN status ELSE "none"
=========================================================================
