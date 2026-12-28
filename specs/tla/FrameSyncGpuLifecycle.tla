------------------------- MODULE FrameSyncGpuLifecycle -------------------------
(*
 * Formal TLA+ specification of GPUI-C Frame-in-Flight Synchronization,
 * Command Buffer Lifecycle, Deferred GPU Resource Destruction, and Device Loss.
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS
    MaxFrames,      \* Frames in flight (e.g., 2 for double-buffering)
    MaxResources    \* Tracked GPU buffers/textures (e.g., 2)

VARIABLES
    deviceState,    \* "Healthy" | "Lost" | "Recovering"
    cmdState,       \* [1..MaxFrames -> {"Free", "Recording", "InFlight"}]
    resState,       \* [1..MaxResources -> {"Free", "Live", "PendingDestroy"}]
    resBoundFrames  \* [1..MaxResources -> SUBSET (1..MaxFrames)]

vars == <<deviceState, cmdState, resState, resBoundFrames>>

Frames == 1..MaxFrames
Resources == 1..MaxResources

TypeInvariant ==
    /\ deviceState \in {"Healthy", "Lost", "Recovering"}
    /\ cmdState \in [Frames -> {"Free", "Recording", "InFlight"}]
    /\ resState \in [Resources -> {"Free", "Live", "PendingDestroy"}]
    /\ resBoundFrames \in [Resources -> SUBSET Frames]

Init ==
    /\ deviceState = "Healthy"
    /\ cmdState = [f \in Frames |-> "Free"]
    /\ resState = [r \in Resources |-> "Free"]
    /\ resBoundFrames = [r \in Resources |-> {}]

CreateResource(r) ==
    /\ deviceState = "Healthy"
    /\ resState[r] = "Free"
    /\ resBoundFrames[r] = {}
    /\ resState' = [resState EXCEPT ![r] = "Live"]
    /\ UNCHANGED <<deviceState, cmdState, resBoundFrames>>

BeginFrame(f) ==
    /\ deviceState = "Healthy"
    /\ cmdState[f] = "Free"
    /\ cmdState' = [cmdState EXCEPT ![f] = "Recording"]
    /\ UNCHANGED <<deviceState, resState, resBoundFrames>>

BindResource(f, r) ==
    /\ deviceState = "Healthy"
    /\ cmdState[f] = "Recording"
    /\ resState[r] = "Live"
    /\ resBoundFrames' = [resBoundFrames EXCEPT ![r] = @ \cup {f}]
    /\ UNCHANGED <<deviceState, cmdState, resState>>

SubmitFrame(f) ==
    /\ deviceState = "Healthy"
    /\ cmdState[f] = "Recording"
    /\ cmdState' = [cmdState EXCEPT ![f] = "InFlight"]
    /\ UNCHANGED <<deviceState, resState, resBoundFrames>>

CompleteFrame(f) ==
    /\ cmdState[f] = "InFlight"
    /\ cmdState' = [cmdState EXCEPT ![f] = "Free"]
    /\ resBoundFrames' = [r \in Resources |-> resBoundFrames[r] \ {f}]
    /\ UNCHANGED <<deviceState, resState>>

\* Request resource destruction: deferred if still bound to any Recording/InFlight frame!
RequestDestroyResource(r) ==
    /\ resState[r] = "Live"
    /\ IF resBoundFrames[r] = {}
       THEN resState' = [resState EXCEPT ![r] = "Free"]
       ELSE resState' = [resState EXCEPT ![r] = "PendingDestroy"]
    /\ UNCHANGED <<deviceState, cmdState, resBoundFrames>>

\* Reclaim deferred resource once no frame references it
ReclaimPendingResource(r) ==
    /\ resState[r] = "PendingDestroy"
    /\ resBoundFrames[r] = {}
    /\ resState' = [resState EXCEPT ![r] = "Free"]
    /\ UNCHANGED <<deviceState, cmdState, resBoundFrames>>

\* Failure scenario: GPU device loss
TriggerDeviceLoss ==
    /\ deviceState = "Healthy"
    /\ deviceState' = "Lost"
    /\ UNCHANGED <<cmdState, resState, resBoundFrames>>

\* Wait for all in-flight fences and reset GPU state during recovery
BeginRecovery ==
    /\ deviceState = "Lost"
    /\ deviceState' = "Recovering"
    /\ cmdState' = [f \in Frames |-> "Free"]
    /\ resBoundFrames' = [r \in Resources |-> {}]
    /\ resState' = [r \in Resources |-> "Free"]

FinishRecovery ==
    /\ deviceState = "Recovering"
    /\ deviceState' = "Healthy"
    /\ UNCHANGED <<cmdState, resState, resBoundFrames>>

Next ==
    \/ \E r \in Resources : CreateResource(r)
    \/ \E f \in Frames : BeginFrame(f)
    \/ \E f \in Frames, r \in Resources : BindResource(f, r)
    \/ \E f \in Frames : SubmitFrame(f)
    \/ \E f \in Frames : CompleteFrame(f)
    \/ \E r \in Resources : RequestDestroyResource(r)
    \/ \E r \in Resources : ReclaimPendingResource(r)
    \/ TriggerDeviceLoss
    \/ BeginRecovery
    \/ FinishRecovery

Fairness ==
    /\ \A f \in Frames : WF_vars(CompleteFrame(f))
    /\ \A r \in Resources : WF_vars(ReclaimPendingResource(r))
    /\ WF_vars(BeginRecovery)
    /\ WF_vars(FinishRecovery)

Spec == Init /\ [][Next]_vars /\ Fairness

\* SAFETY INVARIANTS
NeverFreeInUseResource ==
    \A r \in Resources : (resState[r] = "Free") => (resBoundFrames[r] = {})

BoundFramesAreActive ==
    \A r \in Resources : \A f \in resBoundFrames[r] : cmdState[f] \in {"Recording", "InFlight"}

\* LIVENESS PROPERTIES
DeviceLossRecovers == (deviceState = "Lost") ~> (deviceState = "Healthy")
InFlightFramesComplete ==
    \A f \in Frames : (cmdState[f] = "InFlight") ~> (cmdState[f] = "Free")
=============================================================================
