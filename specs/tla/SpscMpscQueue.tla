------------------------- MODULE SpscMpscQueue -------------------------
(*
 * Formal TLA+ specification of GPUI-C Lock-Free Bounded Ring Buffer Queue.
 * Models atomic head/tail monotonic counters, ring indexing, capacity bounds,
 * and exact FIFO preservation against a reference abstract sequence.
 *)
EXTENDS Naturals, Sequences

CONSTANTS
    Capacity,       \* Power-of-two capacity (e.g., 4)
    MaxProduced     \* Total distinct items produced in bounded model (e.g., 6)

VARIABLES
    buf,            \* [0..(Capacity-1) -> Nat]
    head,           \* Consumer read cursor (monotonic)
    tail,           \* Producer write cursor (monotonic)
    nextVal,        \* Next unique item value to enqueue (1..MaxProduced+1)
    modelQueue,     \* Reference FIFO queue for exact conformance check
    dequeued        \* Sequence of dequeued items

vars == <<buf, head, tail, nextVal, modelQueue, dequeued>>

TypeInvariant ==
    /\ buf \in [0..(Capacity - 1) -> Nat]
    /\ head \in 0..MaxProduced
    /\ tail \in 0..MaxProduced
    /\ head <= tail
    /\ (tail - head) <= Capacity
    /\ nextVal \in 1..(MaxProduced + 1)

Init ==
    /\ buf = [i \in 0..(Capacity - 1) |-> 0]
    /\ head = 0
    /\ tail = 0
    /\ nextVal = 1
    /\ modelQueue = <<>>
    /\ dequeued = <<>>

Enqueue ==
    /\ nextVal <= MaxProduced
    /\ (tail - head) < Capacity
    /\ buf' = [buf EXCEPT ![tail % Capacity] = nextVal]
    /\ tail' = tail + 1
    /\ nextVal' = nextVal + 1
    /\ modelQueue' = Append(modelQueue, nextVal)
    /\ UNCHANGED <<head, dequeued>>

Dequeue ==
    /\ head < tail
    /\ LET item == buf[head % Capacity] IN
       /\ head' = head + 1
       /\ dequeued' = Append(dequeued, item)
       /\ modelQueue' = Tail(modelQueue)
    /\ UNCHANGED <<buf, tail, nextVal>>

Done ==
    /\ nextVal > MaxProduced
    /\ head = tail
    /\ UNCHANGED vars

Next == Enqueue \/ Dequeue \/ Done

Fairness == WF_vars(Dequeue) /\ WF_vars(Enqueue)

Spec == Init /\ [][Next]_vars /\ Fairness

\* SAFETY INVARIANTS
NoOverflow == (tail - head) <= Capacity
NoUnderflow == head <= tail
SizeMatchesModel == (tail - head) = Len(modelQueue)
ContentsMatchModel ==
    \A k \in 0..((tail - head) - 1) :
        buf[(head + k) % Capacity] = modelQueue[k + 1]
StrictFIFODequeued ==
    \A i \in 1..Len(dequeued) : dequeued[i] = i

\* LIVENESS
AllItemsEventuallyDelivered == <>(Len(dequeued) = MaxProduced)
=============================================================================
