----------------------------- MODULE Showcase -----------------------------
EXTENDS Naturals

\* One canvas and one outstanding load. Variant changes and retries both
\* start a fresh mount. A selection during loading supersedes the old tab.
Scenes == 0..5
Absent == 6
Dashboard == 2..6
Editor == {12, 13}
\* Local tags outside the modeled WASM action IDs.
Parity == 14
NoCall == 0
Actions == Dashboard \cup Editor \cup {Parity}

VARIABLES phase, requested, mounted, enabled, dispatched

Toolbar(scene) ==
    CASE scene = 1 -> Dashboard
      [] scene = 2 -> Editor
      [] OTHER -> {}

Init ==
    /\ phase = "loading"
    /\ requested = 0
    /\ mounted = Absent
    /\ enabled = {}
    /\ dispatched = NoCall

Select(scene) ==
    /\ requested' = scene
    /\ UNCHANGED phase
    /\ IF phase = "ready"
       THEN /\ mounted' = scene
            /\ enabled' = Toolbar(scene) \cup {Parity}
       ELSE UNCHANGED <<mounted, enabled>>
    /\ dispatched' = NoCall

Remount ==
    /\ phase \in {"ready", "failed"}
    /\ phase' = "loading"
    /\ UNCHANGED requested
    /\ mounted' = Absent
    /\ enabled' = {}
    /\ dispatched' = NoCall

Finish(ok) ==
    /\ phase = "loading"
    /\ phase' = IF ok THEN "ready" ELSE "failed"
    /\ UNCHANGED requested
    /\ mounted' = IF ok THEN requested ELSE Absent
    /\ enabled' = IF ok THEN Toolbar(requested) \cup {Parity} ELSE {}
    /\ dispatched' = NoCall

\* Try even hidden or stale controls. Only record calls reaching WASM.
\* The parity trace uses a separate handle. Its contents are abstracted.
Attempt(action) ==
    /\ dispatched' = IF action \in enabled THEN action ELSE NoCall
    /\ UNCHANGED <<phase, requested, mounted, enabled>>

Next ==
    \/ \E scene \in Scenes : Select(scene)
    \/ Remount
    \/ \E ok \in BOOLEAN : Finish(ok)
    \/ \E action \in Actions : Attempt(action)

TypeOK ==
    /\ phase \in {"loading", "ready", "failed"}
    /\ requested \in Scenes
    /\ mounted \in Scenes \cup {Absent}
    /\ enabled \subseteq Actions
    /\ dispatched \in Actions \cup {NoCall}

Selection == mounted = IF phase = "ready" THEN requested ELSE Absent

Guarded ==
    /\ (dispatched # NoCall) => dispatched \in enabled
    /\ (Parity \in enabled) <=> (phase = "ready")
    /\ \A a \in Dashboard : (a \in enabled) <=> (mounted = 1)
    /\ \A a \in Editor : (a \in enabled) <=> (mounted = 2)
=============================================================================
