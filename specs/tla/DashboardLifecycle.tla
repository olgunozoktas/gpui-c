----------------------- MODULE DashboardLifecycle -----------------------
EXTENDS Naturals, Sequences

\* Successful visits in scripts/bench_lifecycle.py. Each process starts with
\* one mounted resident per module. Bound both warmup and measurement to two
\* blocks and repeat each temporary lifecycle twice. Omit timing, errors,
\* allocator internals and frame contents. Split records each operation.
Modules == {"a", "b"}
Ops == <<"create", "select", "step", "destroy">>
Warm == 2
Measured == 2
Repeats == 2
Blocks == Warm + Measured

VARIABLES passes, lead, finished, live, block, slot, cycles, state, marks, rows
vars == <<passes, lead, finished, live, block, slot, cycles, state, marks, rows>>
Resident == [m \in Modules |-> 1]
Done == Len(finished) = 2
Closed == live = [m \in Modules |-> 0]
Mode == IF Done THEN "done" ELSE passes[Len(finished) + 1]
Arm == IF (block + slot) % 2 = 0 THEN lead ELSE (IF lead = "a" THEN "b" ELSE "a")
Fresh ==
    /\ live = Resident /\ block = 0 /\ slot = 0 /\ cycles = 0
    /\ state = "absent" /\ marks = <<>> /\ rows = <<>>

Init ==
    /\ passes \in {<<"plain", "split">>, <<"split", "plain">>}
    /\ lead \in Modules /\ finished = <<>> /\ Fresh

Call(op, src, dst) ==
    /\ ~Done /\ block < Blocks /\ cycles < Repeats /\ state = src
    /\ state' = dst
    /\ live' = CASE op = "create" -> [live EXCEPT ![Arm] = @ + 1]
                   [] op = "destroy" -> [live EXCEPT ![Arm] = @ - 1]
                   [] OTHER -> live
    /\ marks' = IF Mode = "split" THEN Append(marks, op) ELSE marks
    /\ cycles' = IF op = "destroy" THEN cycles + 1 ELSE cycles
    /\ UNCHANGED <<passes, lead, finished, block, slot, rows>>

Record ==
    /\ ~Done /\ block < Blocks /\ cycles = Repeats
    /\ rows' = IF block < Warm THEN rows ELSE Append(rows, Arm)
    /\ block' = block + slot /\ slot' = 1 - slot
    /\ cycles' = 0 /\ marks' = <<>>
    /\ UNCHANGED <<passes, lead, finished, live, state>>

\* Release both residents before starting the next process.
Close ==
    /\ ~Done /\ block = Blocks /\ live = Resident
    /\ finished' = Append(finished, [mode |-> Mode, arms |-> rows])
    /\ live' = [m \in Modules |-> live[m] - 1]
    /\ UNCHANGED <<passes, lead, block, slot, cycles, state, marks, rows>>

Next ==
    \/ Call("create", "absent", "created")
    \/ Call("select", "created", "selected")
    \/ Call("step", "selected", "stepped")
    \/ Call("destroy", "stepped", "absent")
    \/ Record
    \/ Close
    \/ /\ ~Done /\ Closed
       /\ live' = Resident /\ block' = 0 /\ slot' = 0 /\ cycles' = 0
       /\ state' = "absent" /\ marks' = <<>> /\ rows' = <<>>
       /\ UNCHANGED <<passes, lead, finished>>
    \/ (Done /\ UNCHANGED vars)

LiveCount ==
    IF Closed THEN block = Blocks /\ state = "absent" /\ finished # <<>>
    ELSE \A m \in Modules :
        live[m] = (IF m = Arm /\ state # "absent" THEN 2 ELSE 1)

Lifecycle ==
    /\ block \in 0..Blocks /\ slot \in 0..1 /\ cycles \in 0..Repeats
    /\ state \in {"absent", "created", "selected", "stepped"}
    /\ cycles = Repeats => state = "absent"
    /\ block = Blocks => slot = 0 /\ cycles = 0 /\ state = "absent"
    /\ IF Closed \/ Mode = "plain" THEN marks = <<>>
       ELSE LET n == CASE state = "absent" -> 0 [] state = "created" -> 1
                          [] state = "selected" -> 2 [] state = "stepped" -> 3
            IN marks = SubSeq(Ops \o Ops, 1, 4 * cycles + n)

Pairing ==
    /\ Len(rows) = (IF block < Warm THEN 0 ELSE 2 * (block - Warm) + slot)
    /\ \A i \in DOMAIN rows : (rows[i] = lead) <=> (i \in {1, 4})
    /\ \A i \in DOMAIN finished :
        /\ finished[i].mode = passes[i]
        /\ Len(finished[i].arms) = 2 * Measured
    /\ Done => Closed /\ finished[1].arms = finished[2].arms

Spec == Init /\ [][Next]_vars /\ WF_vars(Next)
Completion == <>Done
=========================================================================
