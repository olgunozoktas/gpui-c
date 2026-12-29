------------------------------ MODULE FormErrors ------------------------------
\* Abstract login form. Only fields with a published error are rechecked
\* during input. Silent host assignments never publish a new reason.
EXTENDS Naturals, Sequences
VARIABLES draft, published, available, active
vars == <<draft, published, available, active>>
Fields == 1..2
Codes == {"required", "malformed"}
Clear == <<"", "">>
Drafts == [Fields -> 0..2]
Code(i,v) == IF v = 0 THEN "required"
             ELSE IF i = 1 /\ v = 1 THEN "malformed" ELSE ""
Init == /\ draft = <<0,0>> /\ published = Clear
        /\ available = Fields /\ active = TRUE
Submit == /\ published' = [i \in Fields |-> Code(i,draft[i])]
          /\ UNCHANGED <<draft,available,active>>
Edit(i,v,notify) ==
    /\ draft' = [draft EXCEPT ![i] = v]
    /\ published' = IF notify /\ published[i] # ""
                     THEN [published EXCEPT ![i] = Code(i,v)] ELSE published
    /\ UNCHANGED <<available,active>>
Visibility == /\ available' \in SUBSET Fields
              /\ UNCHANGED <<draft,published,active>>
Reset == /\ draft' = <<0,0>> /\ published' = Clear
         /\ UNCHANGED <<active,available>>
Destroy == /\ active' = FALSE /\ UNCHANGED <<draft,published,available>>
Next == IF active THEN Submit \/ Visibility \/ Reset \/ Destroy
        \/ (\E i \in Fields, v \in 0..2, n \in BOOLEAN : Edit(i,v,n))
        ELSE UNCHANGED vars

Report(i) == IF active /\ i \in available /\ published[i] # ""
             THEN <<[id |-> i, code |-> published[i]]>> ELSE <<>>
Result == Report(1) \o Report(2)
Expected == {i \in available : active /\ published[i] \in Codes}
PublishedOnly ==
    /\ draft \in Drafts
    /\ published[2] # "malformed"
    /\ {Result[k].id : k \in DOMAIN Result} = Expected
    /\ \A k \in DOMAIN Result :
        /\ Result[k].code = published[Result[k].id]
        /\ k > 1 => Result[k-1].id < Result[k].id
=============================================================================
