-------------------------- MODULE AppKitClose --------------------------
EXTENDS Naturals, Sequences, FiniteSets
(*
 * One live window and a bounded output FIFO. Ordinary events abstract
 * successful non-coalescing pushes. A close request lives outside the
 * FIFO until gpui_event_push succeeds. Repeated notifications for this
 * window do not start a second close cycle. Teardown is out of scope.
 *)
CONSTANT Capacity
VARIABLES requested, pending, queue, delivered
vars == <<requested, pending, queue, delivered>>

Init ==
    /\ requested = FALSE
    /\ pending = FALSE
    /\ queue = <<>>
    /\ delivered = 0

Request ==
    /\ requested' = TRUE
    /\ pending' = (pending \/ ~requested)
    /\ UNCHANGED <<queue, delivered>>

Ordinary ==
    /\ Len(queue) < Capacity
    /\ queue' = Append(queue, "input")
    /\ UNCHANGED <<requested, pending, delivered>>

PollClose ==
    /\ pending
    /\ IF Len(queue) = Capacity
       THEN UNCHANGED <<pending, queue>>
       ELSE /\ queue' = Append(queue, "close")
            /\ pending' = FALSE
    /\ UNCHANGED <<requested, delivered>>

Pop ==
    /\ queue # <<>>
    /\ delivered' = delivered + (IF Head(queue) = "close" THEN 1 ELSE 0)
    /\ queue' = Tail(queue)
    /\ UNCHANGED <<requested, pending>>

Next == Request \/ Ordinary \/ PollClose \/ Pop

\* Progress requires a running consumer and a retry that gets a slot
\* if ordinary traffic repeatedly frees and refills the FIFO.
Spec == Init /\ [][Next]_vars /\ WF_vars(Pop) /\ SF_vars(PollClose)

Bounded == Len(queue) <= Capacity
QueuedCloses == Cardinality({i \in DOMAIN queue : queue[i] = "close"})
Conservation ==
    (IF requested THEN 1 ELSE 0) =
        (IF pending THEN 1 ELSE 0) + QueuedCloses + delivered

EventuallyDelivered == requested ~> (delivered = 1)
======================================================================
