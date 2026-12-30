---------------------------- MODULE AndroidIme ----------------------------
EXTENDS Naturals, Sequences
CONSTANT Limit

\* Serialized callbacks, two editable targets and two connection identities.
\* Reopening a slot retires its prior identity. Either slot can call back
\* after focus returns or a new surface publishes the same target IDs.
\* Symbols distinguish edits, abstracting encoding, storage and JNI.
Fields == {1, 2}
Slots == {1, 2}
Samples == {<<>>, <<1>>, <<2>>, <<1,2>>, <<2,1>>}

VARIABLES ready, focus, owner, active, value, marked,
          live, committed, pending
vars == <<ready, focus, owner, active, value, marked, live, committed, pending>>

\* The reference stores the provisional suffix separately, with an
\* independent set of callbacks still allowed to edit.
Init ==
    /\ ready = FALSE /\ focus = 0
    /\ owner = [i \in Slots |-> 0] /\ active = 0
    /\ value = [f \in Fields |-> <<>>] /\ marked = 0
    /\ live = {} /\ committed = value /\ pending = <<>>

Visible == [f \in Fields |-> IF f = focus THEN committed[f] \o pending
                             ELSE committed[f]]

\* End composition in place on blur, surface invalidation or reconnect.
Retire ==
    /\ UNCHANGED value /\ marked' = 0
    /\ committed' = Visible /\ pending' = <<>>

Invalidate ==
    /\ \/ /\ ready /\ focus' \in (Fields \cup {0}) \ {focus}
          /\ UNCHANGED ready
       \/ /\ ready' = FALSE /\ UNCHANGED focus
    /\ active' = 0 /\ live' = {}
    /\ UNCHANGED owner /\ Retire

Publish ==
    /\ ~ready /\ ready' = TRUE
    /\ UNCHANGED <<focus, owner, active, value, marked, live, committed, pending>>

Open(i) ==
    /\ ready /\ focus \in Fields
    /\ UNCHANGED <<ready, focus>>
    /\ owner' = [owner EXCEPT ![i] = focus]
    /\ active' = i /\ live' = {i} /\ Retire

Edit(i, op, s) ==
    /\ owner[i] # 0
    /\ UNCHANGED <<ready, focus, owner, active, live>>
    /\ IF ready /\ active = i /\ owner[i] = focus
       THEN LET old == value[focus]
                keep == CASE op = "finish" -> Len(old)
                          [] op = "delete" -> Len(old) - 1
                          [] OTHER -> Len(old) - marked
            IN IF keep + Len(s) \in 0..Limit
               THEN /\ value' = [value EXCEPT ![focus] = SubSeq(old, 1, keep) \o s]
                    /\ marked' = CASE op = "compose" -> Len(s)
                                   [] op = "delete" /\ marked > 0 -> marked - 1
                                   [] OTHER -> 0
               ELSE UNCHANGED <<value, marked>>
       ELSE UNCHANGED <<value, marked>>
    /\ IF i \notin live THEN UNCHANGED <<committed, pending>>
       ELSE CASE op = "finish" -> /\ committed' = Visible /\ pending' = <<>>
              [] op = "delete" ->
                   IF pending # <<>>
                   THEN /\ pending' = SubSeq(pending, 1, Len(pending)-1)
                        /\ UNCHANGED committed
                   ELSE /\ committed' = [committed EXCEPT ![focus] =
                                IF @ = <<>> THEN <<>> ELSE SubSeq(@, 1, Len(@)-1)]
                        /\ UNCHANGED pending
              [] Len(s) > Limit - Len(committed[focus]) -> UNCHANGED <<committed, pending>>
              [] op = "compose" -> /\ UNCHANGED committed /\ pending' = s
              [] OTHER -> /\ committed' = [committed EXCEPT ![focus] = @ \o s]
                          /\ pending' = <<>>

Next ==
    \/ Invalidate
    \/ Publish
    \/ \E i \in Slots :
         \/ Open(i)
         \/ Edit(i, "finish", <<>>)
         \/ Edit(i, "delete", <<>>)
         \/ \E s \in Samples, op \in {"compose", "commit"} : Edit(i, op, s)

CurrentConnection ==
    /\ live = IF active = 0 THEN {} ELSE {active}
    /\ active # 0 => (ready /\ focus \in Fields /\ owner[active] = focus)
    /\ marked # 0 => active # 0

TailEdits ==
    /\ value = Visible /\ marked = Len(pending)
    /\ \A f \in Fields : Len(value[f]) <= Limit
============================================================================
