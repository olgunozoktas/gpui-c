------------------------- MODULE GenerationalHandle -------------------------
(*
 * Formal TLA+ specification of GPUI-C 64-bit Generational SlotMap.
 * Models bounded slots with monotonically increasing generation counters
 * and permanent slot retirement upon generation saturation (preventing ABA).
 *)
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS
    MaxSlots,       \* Bounded slot table capacity (e.g., 3)
    MaxGen          \* Maximum generation before slot retirement (e.g., 3)

VARIABLES
    slotState,      \* Function [1..MaxSlots -> {"Free", "Occupied", "Retired"}]
    slotGen,        \* Function [1..MaxSlots -> 1..MaxGen]
    issuedHandles,  \* Set of [idx |-> i, gen |-> g] ever issued to callers
    liveHandles,    \* Set of currently live handles
    staleHandles    \* Set of handles whose resources have been freed

vars == <<slotState, slotGen, issuedHandles, liveHandles, staleHandles>>

Slots == 1..MaxSlots

TypeInvariant ==
    /\ slotState \in [Slots -> {"Free", "Occupied", "Retired"}]
    /\ slotGen \in [Slots -> 1..MaxGen]
    /\ liveHandles \subseteq issuedHandles
    /\ staleHandles \subseteq issuedHandles

Init ==
    /\ slotState = [i \in Slots |-> "Free"]
    /\ slotGen = [i \in Slots |-> 1]
    /\ issuedHandles = {}
    /\ liveHandles = {}
    /\ staleHandles = {}

\* Allocate a free slot and issue a unique generational handle
Alloc(i) ==
    /\ slotState[i] = "Free"
    /\ LET h == [idx |-> i, gen |-> slotGen[i]] IN
       /\ slotState' = [slotState EXCEPT ![i] = "Occupied"]
       /\ issuedHandles' = issuedHandles \cup {h}
       /\ liveHandles' = liveHandles \cup {h}
       /\ UNCHANGED <<slotGen, staleHandles>>

\* Free a live handle; bump generation or retire slot if MaxGen reached
Free(h) ==
    /\ h \in liveHandles
    /\ slotState[h.idx] = "Occupied"
    /\ slotGen[h.idx] = h.gen
    /\ liveHandles' = liveHandles \ {h}
    /\ staleHandles' = staleHandles \cup {h}
    /\ IF slotGen[h.idx] < MaxGen
       THEN /\ slotGen' = [slotGen EXCEPT ![h.idx] = @ + 1]
            /\ slotState' = [slotState EXCEPT ![h.idx] = "Free"]
       ELSE /\ slotState' = [slotState EXCEPT ![h.idx] = "Retired"]
            /\ UNCHANGED slotGen
    /\ UNCHANGED issuedHandles

\* Attempted dereference of any handle (returns valid iff live)
IsHandleValid(h) ==
    /\ slotState[h.idx] = "Occupied"
    /\ slotGen[h.idx] = h.gen

\* Attempted stale access or double-free (must be safely rejected as no-op)
RejectStale(h) ==
    /\ h \in staleHandles
    /\ ~IsHandleValid(h)
    /\ UNCHANGED vars

Next ==
    \/ \E i \in Slots : Alloc(i)
    \/ \E h \in liveHandles : Free(h)
    \/ \E h \in staleHandles : RejectStale(h)

Spec == Init /\ [][Next]_vars /\ WF_vars(\E h \in liveHandles : Free(h))

\* SAFETY INVARIANTS
NoUseAfterFree ==
    \A h \in staleHandles : ~IsHandleValid(h)

LiveHandlesAlwaysValid ==
    \A h \in liveHandles : IsHandleValid(h)

DisjointLiveAndStale ==
    liveHandles \cap staleHandles = {}

NoDuplicateSlotLive ==
    \A h1, h2 \in liveHandles : (h1.idx = h2.idx) => (h1 = h2)

RetiredNeverReused ==
    \A i \in Slots : (slotState[i] = "Retired") => (slotGen[i] = MaxGen)

\* LIVENESS
LiveCountBounded ==
    Cardinality(liveHandles) <= MaxSlots
=============================================================================
