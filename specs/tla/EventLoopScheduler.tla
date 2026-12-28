------------------------- MODULE EventLoopScheduler -------------------------
(*
 * Formal TLA+ specification of GPUI-C Event Loop & Task Scheduler.
 * Models event-driven sleep, dirty-driven frame rendering, task queueing,
 * cancellation, and deterministic graceful shutdown.
 *)
EXTENDS Naturals, Sequences

CONSTANTS
    MaxTasks,       \* Bounded task queue size (e.g., 3)
    MaxEvents       \* Bounded pending UI events (e.g., 2)

VARIABLES
    loopState,      \* "Sleeping" | "Running" | "ShuttingDown" | "Stopped"
    dirtyFrame,     \* BOOLEAN: true iff UI tree/animation needs redraw
    taskQueue,      \* Sequence of task states ("Pending" | "Cancelled")
    pendingEvents,  \* 0..MaxEvents
    renderedFrames  \* Counter (bounded for model checking via state constraint)

vars == <<loopState, dirtyFrame, taskQueue, pendingEvents, renderedFrames>>

TypeInvariant ==
    /\ loopState \in {"Sleeping", "Running", "ShuttingDown", "Stopped"}
    /\ dirtyFrame \in BOOLEAN
    /\ taskQueue \in Seq({"Pending", "Cancelled"})
    /\ Len(taskQueue) <= MaxTasks
    /\ pendingEvents \in 0..MaxEvents
    /\ renderedFrames \in Nat

Init ==
    /\ loopState = "Sleeping"
    /\ dirtyFrame = FALSE
    /\ taskQueue = <<>>
    /\ pendingEvents = 0
    /\ renderedFrames = 0

\* External event arrives, waking loop if sleeping
PostEvent ==
    /\ loopState \in {"Sleeping", "Running"}
    /\ pendingEvents < MaxEvents
    /\ pendingEvents' = pendingEvents + 1
    /\ loopState' = "Running"
    /\ UNCHANGED <<dirtyFrame, taskQueue, renderedFrames>>

\* Submit async background task
SubmitTask ==
    /\ loopState \in {"Sleeping", "Running"}
    /\ Len(taskQueue) < MaxTasks
    /\ taskQueue' = Append(taskQueue, "Pending")
    /\ loopState' = "Running"
    /\ UNCHANGED <<dirtyFrame, pendingEvents, renderedFrames>>

\* Cancel head task if pending
CancelHeadTask ==
    /\ Len(taskQueue) > 0
    /\ Head(taskQueue) = "Pending"
    /\ taskQueue' = <<"Cancelled">> \o Tail(taskQueue)
    /\ UNCHANGED <<loopState, dirtyFrame, pendingEvents, renderedFrames>>

\* Process one UI event (may mark frame dirty)
ProcessEvent ==
    /\ loopState = "Running"
    /\ pendingEvents > 0
    /\ pendingEvents' = pendingEvents - 1
    /\ dirtyFrame' = TRUE
    /\ UNCHANGED <<loopState, taskQueue, renderedFrames>>

\* Pop and run (or discard if cancelled) one task
ProcessTask ==
    /\ loopState = "Running"
    /\ Len(taskQueue) > 0
    /\ LET t == Head(taskQueue) IN
       /\ taskQueue' = Tail(taskQueue)
       /\ dirtyFrame' = IF t = "Pending" THEN TRUE ELSE dirtyFrame
    /\ UNCHANGED <<loopState, pendingEvents, renderedFrames>>

\* Render frame ONLY when dirty
RenderFrame ==
    /\ loopState = "Running"
    /\ dirtyFrame = TRUE
    /\ renderedFrames < 4
    /\ dirtyFrame' = FALSE
    /\ renderedFrames' = renderedFrames + 1
    /\ UNCHANGED <<loopState, taskQueue, pendingEvents>>

\* Enter zero-CPU event-driven sleep when idle (no events, no tasks, not dirty)
EnterSleep ==
    /\ loopState = "Running"
    /\ pendingEvents = 0
    /\ Len(taskQueue) = 0
    /\ dirtyFrame = FALSE
    /\ loopState' = "Sleeping"
    /\ UNCHANGED <<dirtyFrame, taskQueue, pendingEvents, renderedFrames>>

\* Request graceful shutdown
RequestShutdown ==
    /\ loopState \in {"Sleeping", "Running"}
    /\ loopState' = "ShuttingDown"
    /\ UNCHANGED <<dirtyFrame, taskQueue, pendingEvents, renderedFrames>>

\* Drain remaining tasks, pending events, and pending dirty frames during shutdown
DrainOnShutdown ==
    /\ loopState = "ShuttingDown"
    /\ (Len(taskQueue) > 0 \/ pendingEvents > 0 \/ dirtyFrame = TRUE)
    /\ taskQueue' = <<>>
    /\ pendingEvents' = 0
    /\ dirtyFrame' = FALSE
    /\ UNCHANGED <<loopState, renderedFrames>>

\* Complete shutdown once fully drained (including aborted dirty frame)
FinishShutdown ==
    /\ loopState = "ShuttingDown"
    /\ Len(taskQueue) = 0
    /\ pendingEvents = 0
    /\ dirtyFrame = FALSE
    /\ loopState' = "Stopped"
    /\ UNCHANGED <<dirtyFrame, taskQueue, pendingEvents, renderedFrames>>

\* Terminal stutter after stopped (no deadlock on intentional stop)
Terminated ==
    /\ loopState = "Stopped"
    /\ UNCHANGED vars

Next ==
    \/ PostEvent
    \/ SubmitTask
    \/ CancelHeadTask
    \/ ProcessEvent
    \/ ProcessTask
    \/ RenderFrame
    \/ EnterSleep
    \/ RequestShutdown
    \/ DrainOnShutdown
    \/ FinishShutdown
    \/ Terminated

Fairness ==
    /\ WF_vars(ProcessEvent)
    /\ WF_vars(ProcessTask)
    /\ WF_vars(RenderFrame)
    /\ WF_vars(DrainOnShutdown)
    /\ WF_vars(FinishShutdown)

Spec == Init /\ [][Next]_vars /\ Fairness

\* SAFETY INVARIANTS
SleepImpliesIdle ==
    (loopState = "Sleeping") => (pendingEvents = 0 /\ Len(taskQueue) = 0 /\ ~dirtyFrame)
StoppedImpliesDrained ==
    (loopState = "Stopped") => (pendingEvents = 0 /\ Len(taskQueue) = 0 /\ ~dirtyFrame)

\* TEMPORAL SAFETY & LIVENESS PROPERTIES
StoppedIsTerminal ==
    [](loopState = "Stopped" => [](loopState = "Stopped"))
NoWorkAfterStop ==
    [][loopState = "Stopped" => UNCHANGED <<dirtyFrame, taskQueue, pendingEvents, renderedFrames>>]_vars
ShutdownEventuallyStops ==
    (loopState = "ShuttingDown") ~> (loopState = "Stopped")
=============================================================================
