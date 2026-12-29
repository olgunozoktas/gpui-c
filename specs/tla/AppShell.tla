------------------------------ MODULE AppShell ------------------------------
\* One mounted shell. Each input settles before the next. Width is the
\* container width in CSS pixels, represented by the two boundary cases.
EXTENDS Naturals

VARIABLES width, expanded, current, focus, event
Enabled == {"first", "second"}
Destinations == Enabled \cup {"disabled"}
Narrow == width < 600
Visible == ~Narrow \/ expanded
Focusable == {"heading", "content"}
             \cup (IF Narrow THEN {"toggle"} ELSE {})
             \cup (IF Visible THEN Enabled ELSE {})

Init ==
    /\ width \in {599, 600}
    /\ expanded = FALSE
    /\ current = "first"
    /\ focus = "content"
    /\ event = "mount"

MoveFocus ==
    /\ focus' \in Focusable
    /\ event' = "focus"
    /\ UNCHANGED <<width, expanded, current>>

Toggle ==
    /\ Narrow
    /\ expanded' = ~expanded
    /\ focus' = "toggle"
    /\ event' = "toggle"
    /\ UNCHANGED <<width, current>>

Escape ==
    /\ expanded
    /\ focus \in Enabled \cup {"toggle"}
    /\ expanded' = FALSE
    /\ focus' = "toggle"
    /\ event' = "escape"
    /\ UNCHANGED <<width, current>>

\* Include attempts against hidden or disabled navigation controls.
Navigate(item) ==
    /\ UNCHANGED width
    /\ IF Visible /\ item \in Enabled
          THEN /\ current' = item
               /\ expanded' = FALSE
               /\ focus' = IF Narrow THEN "heading" ELSE item
               /\ event' = "navigate"
          ELSE /\ UNCHANGED <<expanded, current, focus>>
               /\ event' = "ignored"

Resize ==
    /\ width' = IF Narrow THEN 600 ELSE 599
    /\ expanded' = FALSE
    /\ focus' = CASE focus = "toggle" -> current
                   [] ~Narrow /\ focus \in Destinations -> "toggle"
                   [] OTHER -> focus
    /\ event' = CASE Narrow /\ focus = "toggle" -> "restoreCurrent"
                   [] ~Narrow /\ focus \in Destinations -> "restoreToggle"
                   [] OTHER -> "resize"
    /\ UNCHANGED current

Next ==
    MoveFocus \/ Toggle \/ Escape \/ Resize \/ (\E i \in Destinations : Navigate(i))

ValidSelection == current \in Enabled
VisibleFocus == focus \in Focusable
Disclosure == expanded => Narrow
EscapeReturns == event = "escape" => ~expanded /\ focus = "toggle"
SelectionCloses == event = "navigate" => ~expanded /\ focus = (IF Narrow THEN "heading" ELSE current)
RestoreCurrent == event = "restoreCurrent" => focus = current
RestoreToggle == event = "restoreToggle" => focus = "toggle"
=============================================================================
