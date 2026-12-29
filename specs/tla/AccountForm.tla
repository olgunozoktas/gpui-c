---------------------------- MODULE AccountForm -----------------------------
\* One mounted native form. Edits include replacements in the same class.
\* Email syntax is abstract. Length 9 represents every length above eight.
\* Only local actions exist. No transport, raw input or callbacks are modeled.
EXTENDS Naturals
Fields == {"email", "password"}
Emails == {"empty", "malformed", "valid"}
Lengths == 0..9
VARIABLES email, length, focus, errors, success, last, priorErrors, priorLength
vars == <<email, length, focus, errors, success, last, priorErrors, priorLength>>

Init ==
    /\ email = "empty" /\ length = 0
    /\ focus = "email" /\ errors = {} /\ success = FALSE
    /\ last = "init" /\ priorErrors = {} /\ priorLength = 0

Edit(field) ==
    /\ last' = field
    /\ focus' = field
    /\ IF field = "email"
       THEN /\ email' \in Emails /\ UNCHANGED length
       ELSE /\ length' \in Lengths /\ UNCHANGED email
    /\ errors' = errors \ {field}
    /\ success' = FALSE

Submit ==
    /\ last' = "submit"
    /\ UNCHANGED email
    /\ errors' = (IF email = "valid" THEN {} ELSE {"email"})
                \cup (IF length < 8 THEN {"password"} ELSE {})
    /\ success' = (errors' = {})
    /\ length' = IF success' THEN 0 ELSE length
    /\ focus' = IF "email" \in errors' THEN "email"
                ELSE IF "password" \in errors' THEN "password" ELSE focus

Next ==
    \* History distinguishes a cleared password from an empty submission.
    /\ priorLength' = length /\ priorErrors' = errors
    /\ Submit \/ (\E field \in Fields : Edit(field))

CurrentErrors ==
    /\ errors \subseteq Fields
    /\ "email" \in errors => email # "valid"
    /\ "password" \in errors => length < 8

EditFeedback ==
    last \in Fields =>
        /\ ~success
        /\ \A f \in Fields : (f \in errors) <=> (f # last /\ f \in priorErrors)

Submission ==
    last = "submit" =>
        /\ ("email" \in errors) <=> (email \in {"empty", "malformed"})
        /\ ("password" \in errors) <=> (priorLength \in 0..7)
        /\ success <=> (email = "valid" /\ priorLength \in {8,9})
        /\ IF success THEN length = 0
           ELSE /\ length = priorLength
                /\ focus = IF email = "valid" THEN "password" ELSE "email"
=============================================================================
