------------------------- MODULE WaylandInput -------------------------
EXTENDS Sequences
(*
 * One keyboard and surface. Each callback emits an atomic batch of
 * events. A printable key and Backspace repeat, Tab does not. Shortcut
 * represents a text-suppressing modifier. Tick represents a due timer,
 * including a wakeup after cancellation. This abstracts XKB translation,
 * composition, timer arithmetic, queue capacity and client callbacks.
 *)
Keys == {"printable", "backspace", "tab"}
Repeatable == {"printable", "backspace"}
VARIABLES focused, mapped, shortcut, enabled, owner, held, key, event, batch

Init ==
    /\ focused = FALSE /\ mapped = FALSE /\ shortcut = FALSE
    /\ enabled = FALSE /\ owner = "none" /\ held = {}
    /\ key = "none" /\ event = "idle" /\ batch = <<>>

Idle ==
    /\ key' = "none" /\ event' = "idle" /\ batch' = <<>>

\* Forget repeat eligibility even when replacing a valid map with another.
Reset ==
    /\ Idle /\ owner' = "none" /\ held' = {} /\ shortcut' = FALSE
    /\ UNCHANGED enabled
    /\ \/ /\ focused' = ~focused /\ UNCHANGED mapped
       \/ /\ mapped' \in BOOLEAN /\ UNCHANGED focused

Rate ==
    /\ Idle /\ enabled' \in BOOLEAN
    /\ owner' = "none"
    /\ UNCHANGED <<focused, mapped, shortcut, held>>

Modifiers ==
    /\ focused /\ mapped /\ Idle /\ shortcut' = ~shortcut
    /\ owner' = IF shortcut' THEN "none" ELSE owner
    /\ UNCHANGED <<focused, mapped, enabled, held>>

Dispatch(k, action) ==
    /\ key' = k /\ event' = action
    /\ batch' = CASE ~focused -> <<>>
                  [] focused /\ action = "release" -> <<"up">>
                  [] OTHER -> IF mapped /\ ~shortcut /\ k = "printable"
                              THEN <<"down", "text">> ELSE <<"down">>
    /\ UNCHANGED <<focused, mapped, shortcut, enabled>>

Press(k) ==
    /\ Dispatch(k, "press")
    /\ held' = IF focused THEN held \cup {k} ELSE held
    /\ owner' = IF focused /\ mapped /\ enabled /\ ~shortcut /\ k \in Repeatable
                THEN k ELSE "none"

Release(k) ==
    /\ Dispatch(k, "release")
    /\ held' = held \ {k}
    /\ owner' = IF owner = k THEN "none" ELSE owner

Tick ==
    /\ UNCHANGED <<owner, held>>
    /\ IF owner = "none"
       THEN Idle /\ UNCHANGED <<focused, mapped, shortcut, enabled>>
       ELSE Dispatch(owner, "repeat")

Next == Reset \/ Rate \/ Modifiers \/ Tick \/ (\E k \in Keys : Press(k) \/ Release(k))

RepeatValid ==
    /\ owner # "none" => (focused /\ mapped /\ enabled /\ ~shortcut /\ owner \in held \cap Repeatable)
    /\ event = "repeat" => (key = owner /\ owner # "none")

KeyDelivery ==
    /\ (~focused \/ event = "idle") => batch = <<>>
    /\ focused /\ event = "release" => batch = <<"up">>
    /\ focused /\ event \in {"press", "repeat"} =>
        batch \in {<<"down">>, <<"down", "text">>}

TextDelivery ==
    (Len(batch) = 2) <=>
        (focused /\ mapped /\ ~shortcut /\ key = "printable" /\ event \in {"press", "repeat"})
=============================================================================
