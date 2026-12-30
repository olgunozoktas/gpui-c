--------------------------- MODULE FieldViews ---------------------------
EXTENDS Naturals, Sequences

\* One enhanced gallery. History contains platform, empty or legacy fragments, up
\* to three per history. Each step includes synchronous metadata and link
\* updates. Excludes fragment parsing, browser focus outside the tablist,
\* scroll, image requests, decode and the no-script presentation.
Hosts == <<"linux", "windows", "macos", "android", "ios">>
Tabs == DOMAIN Hosts
Blank == 0
Legacy == 6
Routes == Tabs \cup {Blank, Legacy}
Themes == {"light", "dark"}
Keys == {"Left", "Right", "Home", "End"}
Variant(i, mode) ==
    CASE Hosts[i] = "macos" -> "dark"
      [] Hosts[i] = "android" -> "light"
      [] OTHER -> mode

VARIABLES history, cursor, selected, agent, visible, stop, theme, image
vars == <<history, cursor, selected, agent, visible, stop, theme, image>>
current == CHOOSE i \in Tabs : i \in selected
route == history[cursor]

Init ==
    /\ history \in [1..1 -> Routes]
    /\ cursor = 1
    /\ selected = {IF route \in Tabs THEN route ELSE 1}
    /\ agent = selected
    /\ visible = selected
    /\ stop = current
    /\ theme \in Themes
    /\ image = <<current, Variant(current, theme)>>

Show(i) ==
    /\ selected' = (selected \ {current}) \cup {i}
    /\ agent' = selected'
    /\ visible' = (visible \ {current}) \cup {i}
    /\ stop' = i
    /\ image' = <<i, Variant(i, theme)>>
    /\ UNCHANGED theme

Push(i) ==
    /\ cursor < 3
    /\ history' = Append(SubSeq(history, 1, cursor), i)
    /\ cursor' = cursor + 1

\* Pointer or agent activation can choose any tab. Enter/Space choose stop.
Activate(i) ==
    /\ Show(i)
    /\ IF i = route THEN UNCHANGED <<history, cursor>> ELSE Push(i)

KeepView == UNCHANGED <<selected, agent, visible, stop, theme, image>>

FollowLegacy ==
    /\ route # Legacy
    /\ Push(Legacy)
    /\ KeepView

Traverse ==
    /\ cursor' \in DOMAIN history
    /\ cursor' = cursor + 1 \/ cursor = cursor' + 1
    /\ UNCHANGED history
    /\ CASE route' = Legacy -> KeepView
          [] route' = Blank -> Show(1)
          [] OTHER -> Show(route')

LeaveList ==
    /\ stop' = current
    /\ UNCHANGED <<history, cursor, selected, agent, visible, theme, image>>

Move(key) ==
    /\ stop' = CASE key = "Left" -> 1 + ((stop + 3) % 5)
                 [] key = "Right" -> 1 + (stop % 5)
                 [] key = "Home" -> 1
                 [] key = "End" -> 5
    /\ UNCHANGED <<history, cursor, selected, agent, visible, theme, image>>

Sync ==
    /\ theme' \in Themes
    /\ image' = <<current, Variant(current, theme')>>
    /\ UNCHANGED <<history, cursor, selected, agent, visible, stop>>

Next ==
    \/ \E i \in Tabs : Activate(i)
    \/ Traverse \/ FollowLegacy \/ LeaveList
    \/ \E key \in Keys : Move(key)
    \/ Sync

Consistent ==
    /\ Len(history) \in 1..3
    /\ cursor \in DOMAIN history
    /\ stop \in Tabs
    /\ (route \in Tabs => selected = {route})
    /\ (route = Blank => selected = {1})
    /\ selected = {current} /\ agent = selected /\ visible = selected
    /\ image[1] = current
    /\ image[2] = CASE current = 3 -> "dark"
                     [] current = 4 -> "light"
                     [] OTHER -> theme

Navigation ==
    [][ /\ (theme' # theme => UNCHANGED <<history, cursor, stop>>)
        /\ (cursor' # cursor => IF route' = Legacy THEN KeepView ELSE stop' = current')
        /\ (LeaveList => stop' \in selected)
        /\ (\A key \in Keys : Move(key) => UNCHANGED <<selected, history, cursor>>)
        /\ (history' # history =>
              /\ Len(history') = cursor + 1 /\ cursor' = Len(history')
              /\ \A j \in 1..cursor : history'[j] = history[j])
        /\ (Move("Left") => stop' = IF stop = 1 THEN 5 ELSE stop - 1)
        /\ (Move("Right") => stop' = IF stop = 5 THEN 1 ELSE stop + 1)
        /\ (Activate(stop) => selected' = {stop})
      ]_vars
=========================================================================
