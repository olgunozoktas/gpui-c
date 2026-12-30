------------------------- MODULE AndroidAccount -------------------------
\* Serialized host callbacks. Hits are already resolved against the painted
\* account controls. "none" covers a miss or an unsupported virtual ID.
\* No assumptions about pixels, JNI delivery, IME composition or scheduling.
Controls == {"email", "password", "submit"}
Hits == Controls \cup {"none"}
Changes == {"suspend", "resume", "loss", "attach", "resize"}
Inputs == {"down", "up", "cancel", "key", "virtual"}

VARIABLES resumed, surface, snapshot, pressed, event, target, dispatched, validated
vars == <<resumed, surface, snapshot, pressed, event, target, dispatched, validated>>
Ready == resumed /\ surface /\ snapshot

Init ==
    /\ resumed = FALSE /\ surface = FALSE /\ snapshot = FALSE
    /\ pressed = "none" /\ event = "init" /\ target = "none"
    /\ dispatched = FALSE /\ validated = FALSE

\* Replacing an attached surface and resizing to the same dimensions
\* both invalidate the published nodes, even if their IDs will be reused.
Change(e) ==
    /\ e = "resize" => surface
    /\ event' = e /\ target' = "none"
    /\ resumed' = CASE e = "resume" -> TRUE
                    [] e = "suspend" -> FALSE
                    [] OTHER -> resumed
    /\ surface' = CASE e = "attach" -> TRUE
                    [] e = "loss" -> FALSE
                    [] OTHER -> surface
    /\ snapshot' = FALSE /\ pressed' = "none"
    /\ UNCHANGED <<dispatched, validated>>

Paint ==
    /\ resumed /\ surface
    /\ event' = "paint" /\ target' = "none"
    /\ snapshot' = TRUE
    /\ UNCHANGED <<resumed, surface, pressed, dispatched, validated>>

\* A key denotes an otherwise supported key, with "submit" for Enter.
\* Toggle bits make repeated dispatches and validation attempts observable.
Input(e, hit) ==
    /\ event' = e /\ target' = hit
    /\ UNCHANGED <<resumed, surface, snapshot>>
    /\ IF Ready /\ (e # "virtual" \/ hit \in Controls)
       THEN /\ dispatched' = ~dispatched
            /\ pressed' = CASE e = "down" -> hit
                           [] e \in {"cancel", "up"} -> "none"
                           [] OTHER -> pressed
            /\ IF hit = "submit" /\ (e \in {"key", "virtual"} \/
                                     (e = "up" /\ pressed = hit))
               THEN validated' = ~validated
               ELSE UNCHANGED validated
       ELSE UNCHANGED <<pressed, dispatched, validated>>

Next ==
    \/ \E e \in Changes : Change(e)
    \/ Paint
    \/ \E e \in Inputs, hit \in Hits : Input(e, hit)

Published ==
    /\ snapshot => (resumed /\ surface)
    /\ pressed \in Hits
    /\ pressed # "none" => snapshot

\* Inductive press history: every invalidation clears it, and only a
\* new, accepted down can arm it again. Repaint cannot revive an old down.
SafeStep ==
    /\ event' \in Changes => (~snapshot' /\ pressed' = "none")
    /\ ~snapshot /\ snapshot' => event' = "paint"
    /\ event' \in {"up", "cancel"} => pressed' = "none"
    /\ pressed' # "none" /\ pressed' # pressed =>
         (Ready /\ event' = "down" /\ target' = pressed')
    /\ (dispatched' # dispatched) <=>
         (Ready /\ event' \in Inputs /\ ~(event' = "virtual" /\ target' = "none"))
    /\ (validated' # validated) <=>
         (Ready /\ target' = "submit" /\
           (event' \in {"key", "virtual"} \/ (event' = "up" /\ pressed = "submit")))

Safety == [][SafeStep]_vars
=========================================================================
