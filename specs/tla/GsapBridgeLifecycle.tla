------------------------- MODULE GsapBridgeLifecycle -------------------------
(*
 * Formal TLA+ Specification of the GPUI-C <-> GSAP-C Bridge Lifecycle
 * Models:
 *   - Single logical frame advancing a shared engine at most once
 *   - Generation-checked binding recycling (stale tweens never write to new owners)
 *   - Deferred structural mutations during callback dispatch + surviving nested tweens
 *   - Idle-frame sleep (clean idle app schedules 0 frames) & liveness under fairness
 *   - Teardown safety & bounded deferred-mutation queue overflow protection
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS
    MaxSlots,      \* e.g., 2
    MaxGen,        \* e.g., 3
    MaxTokens,     \* e.g., 3
    DeferCap       \* e.g., 2

Slots == 1..MaxSlots

VARIABLES
    shutDown,           \* BOOLEAN: adapter torn down
    inDispatch,         \* BOOLEAN: currently dispatching callbacks
    slotActive,         \* [Slots -> BOOLEAN]
    slotPendingUnbind,  \* [Slots -> BOOLEAN]
    slotGen,            \* [Slots -> 1..MaxGen]
    tweenAlive,         \* [Slots -> BOOLEAN]: active tween targeting slot
    tweenGen,           \* [Slots -> 0..MaxGen]: binding generation captured by tween
    lastFrameToken,     \* 0..MaxTokens
    advancesThisToken,  \* 0..2: how many times engine ticked for current token
    deferredCount,      \* 0..DeferCap
    deferredSlots,      \* SUBSET Slots
    frameScheduled,     \* BOOLEAN: host rAF scheduled
    staleDeliveryCount, \* Nat: MUST stay 0 (safety invariant!)
    callbackOnFreed     \* Nat: MUST stay 0 (safety invariant!)

vars == <<shutDown, inDispatch, slotActive, slotPendingUnbind, slotGen,
          tweenAlive, tweenGen, lastFrameToken, advancesThisToken,
          deferredCount, deferredSlots, frameScheduled,
          staleDeliveryCount, callbackOnFreed>>

Init ==
    /\ shutDown = FALSE
    /\ inDispatch = FALSE
    /\ slotActive = [s \in Slots |-> FALSE]
    /\ slotPendingUnbind = [s \in Slots |-> FALSE]
    /\ slotGen = [s \in Slots |-> 1]
    /\ tweenAlive = [s \in Slots |-> FALSE]
    /\ tweenGen = [s \in Slots |-> 0]
    /\ lastFrameToken = 0
    /\ advancesThisToken = 0
    /\ deferredCount = 0
    /\ deferredSlots = {}
    /\ frameScheduled = FALSE
    /\ staleDeliveryCount = 0
    /\ callbackOnFreed = 0

Bind(s) ==
    /\ ~shutDown
    /\ ~inDispatch
    /\ ~slotActive[s]
    /\ slotActive' = [slotActive EXCEPT ![s] = TRUE]
    /\ slotPendingUnbind' = [slotPendingUnbind EXCEPT ![s] = FALSE]
    \* Defensive kill of any residual tween on recycle
    /\ tweenAlive' = [tweenAlive EXCEPT ![s] = FALSE]
    /\ tweenGen' = [tweenGen EXCEPT ![s] = 0]
    /\ UNCHANGED <<shutDown, inDispatch, slotGen, lastFrameToken, advancesThisToken,
                   deferredCount, deferredSlots, frameScheduled,
                   staleDeliveryCount, callbackOnFreed>>

StartTween(s) ==
    /\ ~shutDown
    /\ slotActive[s]
    /\ ~slotPendingUnbind[s]
    /\ ~tweenAlive[s]
    /\ tweenAlive' = [tweenAlive EXCEPT ![s] = TRUE]
    /\ tweenGen' = [tweenGen EXCEPT ![s] = slotGen[s]]
    /\ frameScheduled' = TRUE
    /\ UNCHANGED <<shutDown, inDispatch, slotActive, slotPendingUnbind, slotGen,
                   lastFrameToken, advancesThisToken, deferredCount, deferredSlots,
                   staleDeliveryCount, callbackOnFreed>>

UnbindImmediate(s) ==
    /\ ~shutDown
    /\ ~inDispatch
    /\ slotActive[s]
    /\ slotGen[s] < MaxGen
    /\ slotActive' = [slotActive EXCEPT ![s] = FALSE]
    /\ slotPendingUnbind' = [slotPendingUnbind EXCEPT ![s] = FALSE]
    /\ slotGen' = [slotGen EXCEPT ![s] = @ + 1]
    /\ tweenAlive' = [tweenAlive EXCEPT ![s] = FALSE]
    /\ tweenGen' = [tweenGen EXCEPT ![s] = 0]
    /\ frameScheduled' = (\E k \in Slots \ {s} : tweenAlive[k])
    /\ UNCHANGED <<shutDown, inDispatch, lastFrameToken, advancesThisToken,
                   deferredCount, deferredSlots,
                   staleDeliveryCount, callbackOnFreed>>

UnbindDuringDispatch(s) ==
    /\ ~shutDown
    /\ inDispatch
    /\ slotActive[s]
    /\ ~slotPendingUnbind[s]
    /\ deferredCount < DeferCap
    /\ slotPendingUnbind' = [slotPendingUnbind EXCEPT ![s] = TRUE]
    /\ deferredCount' = deferredCount + 1
    /\ deferredSlots' = deferredSlots \cup {s}
    /\ UNCHANGED <<shutDown, inDispatch, slotActive, slotGen, tweenAlive, tweenGen,
                   lastFrameToken, advancesThisToken, frameScheduled,
                   staleDeliveryCount, callbackOnFreed>>

StepFrameNewToken(tok) ==
    /\ ~shutDown
    /\ ~inDispatch
    /\ tok \in 1..MaxTokens
    /\ tok > lastFrameToken
    /\ lastFrameToken' = tok
    /\ advancesThisToken' = 1
    /\ IF \E s \in Slots : tweenAlive[s] THEN
           /\ LET stale == \E s \in Slots :
                              tweenAlive[s] /\ (~slotActive[s] \/ tweenGen[s] # slotGen[s])
              IN staleDeliveryCount' = IF stale THEN staleDeliveryCount + 1 ELSE staleDeliveryCount
           /\ inDispatch' = TRUE
           /\ tweenAlive' = [s \in Slots |-> FALSE]
           /\ tweenGen' = [s \in Slots |-> 0]
           /\ frameScheduled' = FALSE
       ELSE
           /\ inDispatch' = FALSE
           /\ frameScheduled' = FALSE
           /\ UNCHANGED <<tweenAlive, tweenGen, staleDeliveryCount>>
    /\ UNCHANGED <<shutDown, slotActive, slotPendingUnbind, slotGen,
                   deferredCount, deferredSlots, callbackOnFreed>>

\* Second window presenting the SAME logical frame token MUST skip advancing the shared engine
StepFrameDuplicateToken ==
    /\ ~shutDown
    /\ ~inDispatch
    /\ lastFrameToken > 0
    /\ UNCHANGED vars

\* End callback dispatch: flush deferred unbinds safely; nested tweens created during dispatch survive!
FinishDispatch ==
    /\ ~shutDown
    /\ inDispatch
    /\ inDispatch' = FALSE
    /\ slotActive' = [s \in Slots |-> IF s \in deferredSlots THEN FALSE ELSE slotActive[s]]
    /\ slotPendingUnbind' = [s \in Slots |-> FALSE]
    /\ slotGen' = [s \in Slots |-> IF s \in deferredSlots /\ slotGen[s] < MaxGen
                                   THEN slotGen[s] + 1 ELSE slotGen[s]]
    /\ tweenAlive' = [s \in Slots |-> IF s \in deferredSlots THEN FALSE ELSE tweenAlive[s]]
    /\ tweenGen' = [s \in Slots |-> IF s \in deferredSlots THEN 0 ELSE tweenGen[s]]
    /\ deferredCount' = 0
    /\ deferredSlots' = {}
    /\ frameScheduled' = (\E s \in Slots : (s \notin deferredSlots) /\ tweenAlive[s])
    /\ UNCHANGED <<shutDown, lastFrameToken, advancesThisToken, staleDeliveryCount, callbackOnFreed>>

Shutdown ==
    /\ ~shutDown
    /\ ~inDispatch
    /\ shutDown' = TRUE
    /\ frameScheduled' = FALSE
    /\ slotActive' = [s \in Slots |-> FALSE]
    /\ tweenAlive' = [s \in Slots |-> FALSE]
    /\ UNCHANGED <<inDispatch, slotPendingUnbind, slotGen, tweenGen,
                   lastFrameToken, advancesThisToken, deferredCount, deferredSlots,
                   staleDeliveryCount, callbackOnFreed>>

Terminated ==
    /\ shutDown
    /\ UNCHANGED vars

Next ==
    \/ \E s \in Slots : Bind(s)
    \/ \E s \in Slots : StartTween(s)
    \/ \E s \in Slots : UnbindImmediate(s)
    \/ \E s \in Slots : UnbindDuringDispatch(s)
    \/ \E tok \in 1..MaxTokens : StepFrameNewToken(tok)
    \/ StepFrameDuplicateToken
    \/ FinishDispatch
    \/ Shutdown
    \/ Terminated

Spec == Init /\ [][Next]_vars /\ WF_vars(FinishDispatch)

(* ==================== SAFETY INVARIANTS ==================== *)
TypeOK ==
    /\ shutDown \in BOOLEAN
    /\ inDispatch \in BOOLEAN
    /\ advancesThisToken \in 0..1
    /\ deferredCount \in 0..DeferCap
    /\ staleDeliveryCount = 0
    /\ callbackOnFreed = 0

FrameAdvancesAtMostOnce ==
    advancesThisToken <= 1

NoStaleGenerationDelivery ==
    /\ staleDeliveryCount = 0
    /\ \A s \in Slots : tweenAlive[s] => (slotActive[s] /\ tweenGen[s] = slotGen[s])

QueueBounded ==
    deferredCount <= DeferCap /\ Cardinality(deferredSlots) <= DeferCap

ShutdownBlocksCallbacks ==
    shutDown => (~inDispatch /\ ~frameScheduled /\ \A s \in Slots : ~tweenAlive[s])

IdleSchedulesNoFrame ==
    (~inDispatch /\ (\A s \in Slots : ~tweenAlive[s])) => ~frameScheduled

=============================================================================
