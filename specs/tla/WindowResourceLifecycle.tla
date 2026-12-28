------------------------- MODULE WindowResourceLifecycle -------------------------
(*
 * Formal TLA+ specification of GPUI-C Window, Surface, Frame Arena,
 * and OOM / Surface-Loss Lifecycle Safety.
 *)
EXTENDS Naturals

VARIABLES
    winState,       \* "Init" | "Active" | "Resizing" | "Minimized" | "Closing" | "Destroyed"
    hasSurface,     \* BOOLEAN
    hasArena,       \* BOOLEAN
    rendering       \* BOOLEAN

vars == <<winState, hasSurface, hasArena, rendering>>

TypeInvariant ==
    /\ winState \in {"Init", "Active", "Resizing", "Minimized", "Closing", "Destroyed"}
    /\ hasSurface \in BOOLEAN
    /\ hasArena \in BOOLEAN
    /\ rendering \in BOOLEAN

Init ==
    /\ winState = "Init"
    /\ hasSurface = FALSE
    /\ hasArena = FALSE
    /\ rendering = FALSE

CreateSuccess ==
    /\ winState = "Init"
    /\ winState' = "Active"
    /\ hasSurface' = TRUE
    /\ hasArena' = TRUE
    /\ rendering' = FALSE

CreateOOMFail ==
    /\ winState = "Init"
    /\ winState' = "Destroyed"
    /\ hasSurface' = FALSE
    /\ hasArena' = FALSE
    /\ rendering' = FALSE

BeginRender ==
    /\ winState = "Active"
    /\ hasSurface = TRUE
    /\ hasArena = TRUE
    /\ rendering = FALSE
    /\ rendering' = TRUE
    /\ UNCHANGED <<winState, hasSurface, hasArena>>

EndRender ==
    /\ rendering = TRUE
    /\ rendering' = FALSE
    /\ UNCHANGED <<winState, hasSurface, hasArena>>

BeginResize ==
    /\ winState = "Active"
    /\ rendering = FALSE
    /\ winState' = "Resizing"
    /\ UNCHANGED <<hasSurface, hasArena, rendering>>

FinishResize ==
    /\ winState = "Resizing"
    /\ winState' = "Active"
    /\ hasSurface' = TRUE
    /\ UNCHANGED <<hasArena, rendering>>

SurfaceLost ==
    /\ winState = "Active"
    /\ rendering = FALSE
    /\ hasSurface = TRUE
    /\ hasSurface' = FALSE
    /\ winState' = "Resizing"
    /\ UNCHANGED <<hasArena, rendering>>

Minimize ==
    /\ winState = "Active"
    /\ rendering = FALSE
    /\ winState' = "Minimized"
    /\ UNCHANGED <<hasSurface, hasArena, rendering>>

Restore ==
    /\ winState = "Minimized"
    /\ winState' = "Active"
    /\ UNCHANGED <<hasSurface, hasArena, rendering>>

RequestClose ==
    /\ winState \in {"Active", "Resizing", "Minimized"}
    /\ winState' = "Closing"
    /\ UNCHANGED <<hasSurface, hasArena, rendering>>

Destroy ==
    /\ winState = "Closing"
    /\ rendering = FALSE
    /\ winState' = "Destroyed"
    /\ hasSurface' = FALSE
    /\ hasArena' = FALSE
    /\ rendering' = FALSE

Terminated ==
    /\ winState = "Destroyed"
    /\ UNCHANGED vars

Next ==
    \/ CreateSuccess
    \/ CreateOOMFail
    \/ BeginRender
    \/ EndRender
    \/ BeginResize
    \/ FinishResize
    \/ SurfaceLost
    \/ Minimize
    \/ Restore
    \/ RequestClose
    \/ Destroy
    \/ Terminated

Fairness ==
    /\ WF_vars(EndRender)
    /\ WF_vars(FinishResize)
    /\ WF_vars(Destroy)

Spec == Init /\ [][Next]_vars /\ Fairness

\* SAFETY INVARIANTS
NoRenderWhenDestroyedOrMinimized ==
    rendering => (winState \in {"Active", "Closing"} /\ hasSurface /\ hasArena)

NoResourceLeakOnDestroy ==
    (winState = "Destroyed") => (~hasSurface /\ ~hasArena /\ ~rendering)

\* LIVENESS
ClosingEventuallyDestroyed ==
    (winState = "Closing") ~> (winState = "Destroyed")
=============================================================================
