---------------------------- MODULE KitDrawer ----------------------------
\* One settled browser event per step, including agent publication.
\* Desktop navigation is always visible and never a drawer.
VARIABLES compact, drawer, shield, expanded, finder, focus, activated, event

Init ==
    /\ compact \in BOOLEAN
    /\ drawer = FALSE /\ shield = FALSE /\ expanded = FALSE
    /\ finder = FALSE /\ focus = "page"
    /\ activated = FALSE /\ event = "init"

Navigation(show) ==
    /\ drawer' = show
    /\ shield' = show
    /\ expanded' = show

\* "outside" targets an underlying page action unless intercepted.
\* Tab to the menu remains inside the navigation area. Tab out does not.
PageEvents == {"toggle", "escape", "outside", "tabOut", "tabMenu",
               "tabLink", "follow", "search", "focusShield"}

Page(e) ==
    /\ ~finder
    /\ (e \in {"toggle", "tabMenu"} => compact)
    /\ (e \in {"escape", "focusShield"} => drawer)
    /\ (e \in {"tabLink", "follow"} => (~compact \/ drawer))
    /\ event' = e
    /\ UNCHANGED compact
    /\ activated' = (e = "outside" /\ ~shield)
    /\ finder' = (e = "search")
    /\ Navigation(IF e = "toggle" THEN ~drawer
                  ELSE drawer /\ e \in {"tabMenu", "tabLink", "focusShield"})
    /\ focus' = CASE finder' -> "finder"
                   [] e = "toggle" -> IF drawer THEN "menu" ELSE "link"
                   [] e = "focusShield" -> "shield"
                   [] e = "tabLink" -> "link"
                   [] e \in {"escape", "tabMenu"} \/ (e = "outside" /\ shield) -> "menu"
                   [] OTHER -> "page"

CloseFinder ==
    /\ finder /\ finder' = FALSE
    /\ event' = "close"
    /\ focus' \in (IF compact THEN {"menu", "page"} ELSE {"link", "page"})
    /\ activated' = FALSE
    /\ UNCHANGED <<compact, drawer, shield, expanded>>

\* Rotation crosses the compact breakpoint. A modal remains in front.
Rotate ==
    /\ compact' = ~compact
    /\ Navigation(FALSE)
    /\ event' = "rotate" /\ activated' = FALSE
    /\ UNCHANGED finder
    /\ focus' = IF finder \/ (compact /\ focus = "link") THEN focus ELSE "page"

Next == Rotate \/ CloseFinder \/ (\E e \in PageEvents : Page(e))

Consistent ==
    /\ drawer => (compact /\ ~finder /\ focus \in {"menu", "link", "shield"})
    /\ (focus = "shield" => shield)
    /\ shield = drawer /\ expanded = drawer
    /\ finder <=> (focus = "finder")
    /\ (focus = "link") => (~compact \/ drawer)
    /\ (focus = "menu") => compact

Dismissed ==
    /\ (event \in {"rotate", "escape", "outside", "tabOut", "follow", "search"} => ~drawer)
    /\ (event = "escape" => focus = "menu")
    /\ (event = "tabOut" => focus = "page")

\* Check against the pre-event drawer, independently of the shield.
NoClickThrough ==
    [][ (event' = "outside" /\ drawer) => (~activated' /\ focus' = "menu") ]_
       <<compact, drawer, shield, expanded, finder, focus, activated, event>>
==========================================================================
