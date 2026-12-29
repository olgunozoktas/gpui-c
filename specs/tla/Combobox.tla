----------------------------- MODULE Combobox ------------------------------
EXTENDS Naturals, FiniteSets

\* One required picker. Keys stand for source order, never labels.
\* Abstract each completed search as any subset, including no matches.
Keys == 1..4
Enabled == Keys \ {2}
Width == 2
Navigation == {"down", "up", "home", "end"}
First(rows) == IF rows = {} THEN 0 ELSE CHOOSE i \in rows : \A j \in rows : i <= j
Last(rows) == IF rows = {} THEN 0 ELSE CHOOSE i \in rows : \A j \in rows : i >= j
Rank(rows, i) == Cardinality({j \in rows : j <= i})

VARIABLES initial, state, event
vars == <<initial, state, event>>

Closed(key) ==
    [chosen |-> key, open |-> FALSE, composing |-> FALSE, matches |-> Keys,
     active |-> 0, offset |-> 0, result |-> "idle"]

Init ==
    /\ initial \in Enabled \cup {0}
    /\ state = Closed(initial)
    /\ event = "mount"

Available == state.matches \cap Enabled
Visible ==
    {i \in state.matches : Rank(state.matches, i) \in (state.offset+1)..(state.offset+Width)}

\* Keep the active key in the two-row window, counting disabled matches.
Show(s, i) ==
    LET pos == Rank(s.matches, i)
        start == IF pos > s.offset + Width THEN pos - Width
                 ELSE IF pos = 0 THEN 0
                 ELSE IF pos <= s.offset THEN pos - 1 ELSE s.offset
    IN [s EXCEPT !.open = TRUE, !.active = i, !.offset = start]

Search ==
    /\ event' = IF state.composing THEN "compositionend" ELSE "input"
    /\ \E rows \in SUBSET Keys :
          state' = Show([Closed(0) EXCEPT !.matches = rows], First(rows \cap Enabled))

Compose ==
    /\ event' = "imeInput"
    /\ state' = [Closed(0) EXCEPT !.composing = TRUE]

Navigate ==
    /\ ~state.composing
    /\ event' \in Navigation
    /\ LET later == {i \in Available : i > state.active}
           earlier == {i \in Available : i < state.active}
           down == IF later = {} THEN Last(Available) ELSE First(later)
           up == IF state.active = 0 THEN Last(Available)
                 ELSE IF earlier = {} THEN First(Available) ELSE Last(earlier)
           target == CASE event' = "down" -> down
                       [] event' = "up" -> up
                       [] event' = "home" -> First(Available)
                       [] OTHER -> Last(Available)
       IN state' = Show(state, target)

Dismiss ==
    /\ state.open
    /\ event' \in {"escape", "tab"}
    /\ state' = [state EXCEPT !.open = FALSE, !.active = 0, !.offset = 0]

Choose ==
    /\ state.open
    /\ ~state.composing
    /\ event' \in {"enter", "click"}
    /\ \E i \in Visible \cap Enabled :
          /\ event' = "click" \/ i = state.active
          /\ state' = Closed(i)

Submit ==
    /\ ~state.composing
    /\ event' = "submit"
    /\ state' = [state EXCEPT !.result = IF state.chosen = 0 THEN "required" ELSE "accepted"]

Next ==
    /\ UNCHANGED initial
    /\ IF event = "destroy" THEN UNCHANGED vars
       ELSE \/ Search \/ Compose \/ Navigate \/ Dismiss \/ Choose \/ Submit
            \/ /\ event' = "reset"
               /\ state' = Closed(initial)
            \/ /\ event' \in {"clear", "destroy"}
               /\ state' = Closed(0)

Spec == Init /\ [][Next]_vars

Selection ==
    /\ state.chosen \in Enabled \cup {0}
    /\ state.composing => (state.chosen = 0 /\ ~state.open)
    /\ event \in {"clear", "input", "compositionend", "imeInput"} => state.chosen = 0

ActiveDescendant ==
    /\ (state.active # 0) = (state.open /\ Available # {})
    /\ state.active # 0 => state.active \in Visible \cap Enabled
    /\ Cardinality(Visible) <= Width

Required ==
    /\ (state.result = "required" => state.chosen = 0)
    /\ (state.result = "accepted" => state.chosen \in Enabled)
    /\ event = "submit" => state.result # "idle"

ResetState ==
    event \in {"mount", "reset"} =>
        /\ state.chosen = initial
        /\ ~state.open /\ ~state.composing
        /\ state.result = "idle" /\ state.matches = Keys

Detached == event = "destroy" => (~state.open /\ state.chosen = 0 /\ state.active = 0)

Changes ==
    [][ /\ event = "destroy" => UNCHANGED vars
        /\ event' \in {"enter", "click"} =>
              /\ ~state.composing /\ state.open
              /\ state'.chosen \in Visible \cap Enabled
              /\ event' = "enter" => state'.chosen = state.active
              /\ ~state'.open /\ state'.result = "idle"
        /\ event' \in {"escape", "tab"} =>
              /\ ~state'.open /\ UNCHANGED <<state.chosen, state.matches>>
        /\ event' = "submit" => UNCHANGED state.chosen
        /\ event' \in Navigation =>
              /\ UNCHANGED <<state.chosen, state.matches>>
              /\ event' = "home" => state'.active = First(Available)
              /\ event' = "end" => state'.active = Last(Available)
              /\ (event' = "down" /\ state.active < Last(Available)) =>
                    state'.active > state.active
              /\ (event' = "up" /\ state.active > First(Available)) =>
                    state'.active < state.active
     ]_vars
=============================================================================
