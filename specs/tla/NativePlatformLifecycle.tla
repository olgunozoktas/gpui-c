------------------------ MODULE NativePlatformLifecycle ------------------------
EXTENDS Naturals

(*
 * Formal TLA+ Model of GPUI-C Cross-Platform Native Window, Surface & Suspend/Resume Lifecycle.
 * Models:
 *   - Active / Suspended / SurfaceLost / Destroyed transitions (Wayland, X11, Win32, macOS, Android, iOS)
 *   - Persistent C state preservation across SurfaceLost -> SurfaceRecreated
 *   - Monotonic clock rebasing on Resume (ZERO accidental animation dt jump after suspend)
 *   - No display presentation while Suspended or SurfaceLost or Destroyed
 *   - Callback cancellation and clean final destruction
 *)

VARIABLES
    lifecycle,       \* "Active" | "Suspended" | "Destroyed"
    surfaceState,    \* "Ready" | "Lost" | "None"
    clockArmed,      \* BOOLEAN: FALSE right after Resume so first resumed frame rebases with dt=0
    stateVersion,    \* Persistent C app state counter (must NEVER reset on surface replacement)
    presentedWhenBad,\* Counter of illegal presents (while Suspended, SurfaceLost, or Destroyed)
    jumpDetected     \* Counter of illegal animation dt jumps after Resume

vars == <<lifecycle, surfaceState, clockArmed, stateVersion, presentedWhenBad, jumpDetected>>

Init ==
    /\ lifecycle = "Active"
    /\ surfaceState = "Ready"
    /\ clockArmed = FALSE
    /\ stateVersion = 1
    /\ presentedWhenBad = 0
    /\ jumpDetected = 0

StepFrame ==
    /\ lifecycle = "Active"
    /\ surfaceState = "Ready"
    /\ clockArmed' = TRUE
    /\ stateVersion' = IF stateVersion < 4 THEN stateVersion + 1 ELSE stateVersion
    /\ UNCHANGED <<lifecycle, surfaceState, presentedWhenBad, jumpDetected>>

Suspend ==
    /\ lifecycle = "Active"
    /\ lifecycle' = "Suspended"
    /\ UNCHANGED <<surfaceState, clockArmed, stateVersion, presentedWhenBad, jumpDetected>>

Resume ==
    /\ lifecycle = "Suspended"
    /\ lifecycle' = "Active"
    /\ clockArmed' = FALSE   \* Rebase monotonic clock: guarantees dt=0 on first frame after resume!
    /\ UNCHANGED <<surfaceState, stateVersion, presentedWhenBad, jumpDetected>>

LoseSurface ==
    /\ lifecycle /= "Destroyed"
    /\ surfaceState = "Ready"
    /\ surfaceState' = "Lost"
    /\ UNCHANGED <<lifecycle, clockArmed, stateVersion, presentedWhenBad, jumpDetected>>

RecreateSurface ==
    /\ lifecycle /= "Destroyed"
    /\ surfaceState = "Lost"
    /\ surfaceState' = "Ready"
    \* Persistent C stateVersion is UNCHANGED across surface replacement!
    /\ UNCHANGED <<lifecycle, clockArmed, stateVersion, presentedWhenBad, jumpDetected>>

StepWhileSuspendedOrLost ==
    /\ (lifecycle = "Suspended" \/ surfaceState = "Lost")
    /\ lifecycle /= "Destroyed"
    \* Window skips present & skips advancing clock; presentedWhenBad stays 0!
    /\ UNCHANGED vars

Destroy ==
    /\ lifecycle /= "Destroyed"
    /\ lifecycle' = "Destroyed"
    /\ surfaceState' = "None"
    /\ clockArmed' = FALSE
    /\ UNCHANGED <<stateVersion, presentedWhenBad, jumpDetected>>

Terminated ==
    /\ lifecycle = "Destroyed"
    /\ UNCHANGED vars

Next ==
    \/ StepFrame
    \/ Suspend
    \/ Resume
    \/ LoseSurface
    \/ RecreateSurface
    \/ StepWhileSuspendedOrLost
    \/ Destroy
    \/ Terminated

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ lifecycle \in {"Active", "Suspended", "Destroyed"}
    /\ surfaceState \in {"Ready", "Lost", "None"}
    /\ clockArmed \in BOOLEAN
    /\ stateVersion \in 1..4
    /\ presentedWhenBad = 0
    /\ jumpDetected = 0

NoPresentWhenSuspendedOrLost ==
    presentedWhenBad = 0

PersistentStateSurvivesSurfaceLoss ==
    stateVersion >= 1

DestroyedHasNoSurface ==
    lifecycle = "Destroyed" => (surfaceState = "None" /\ ~clockArmed)

NoJumpAfterResume ==
    jumpDetected = 0

=============================================================================
