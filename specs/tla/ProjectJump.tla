---------------------------- MODULE ProjectJump ----------------------------
\* One paged browser, two items per page. Results are represented by
\* one-based ranks after ordering. ProjectPages checks ordering and pin
\* identity. Here a pin can relocate the focused item to any result rank.
\* Drafts abstract parsing to candidate numbers, blank and malformed.
\* Browser checks cover actual strings, DOM focus and stale controls.
EXTENDS Naturals

VARIABLES count, page, draft, error, focus, top, bottom, event
vars == <<count, page, draft, error, focus, top, bottom, event>>

Counts == 0..5
FilterFocus == 0
InputFocus == 6
Pages == (count + 1) \div 2
First == IF count = 0 THEN 0 ELSE 1
Blank == 5
Malformed == 6
Candidates == (0..4) \cup {Blank, Malformed}
Restored == IF page = 0 THEN Blank ELSE page
Pager == [current |-> page, total |-> Pages,
          previous |-> page > 1, next |-> page < Pages]

\* Every render overwrites any pending edit and publishes both pagers.
Render ==
    /\ draft' = Restored' /\ error' = FALSE
    /\ top' = Pager' /\ bottom' = Pager'

Init ==
    /\ count = 5 /\ page = First /\ draft = Restored /\ error = FALSE
    /\ top = Pager /\ bottom = Pager
    /\ focus = FilterFocus /\ event = "init"

Refine ==
    /\ event' = "filter" /\ count' \in Counts
    /\ page' = First' /\ focus' = FilterFocus /\ Render

Pin ==
    /\ event' = "pin" /\ UNCHANGED count
    /\ focus' \in 1..count /\ page' = (focus' + 1) \div 2 /\ Render

Navigate(target) ==
    /\ UNCHANGED count /\ page' = target
    /\ focus' = 2 * (page' - 1) + 1 /\ Render

Step(pager) ==
    \/ pager.previous /\ event' = "prev" /\ Navigate(page - 1)
    \/ pager.next /\ event' = "next" /\ Navigate(page + 1)

Stay ==
    /\ focus' = InputFocus
    /\ UNCHANGED <<count, page, top, bottom>>

Jump ==
    /\ Pages > 1
    /\ \/ /\ event' = "edit" /\ Stay
          /\ draft' \in Candidates /\ error' = FALSE
       \/ /\ event' = "escape" /\ Stay
          /\ draft' = page /\ error' = FALSE
       \/ /\ event' = "submit"
          /\ IF draft \in 1..Pages THEN Navigate(draft)
             ELSE Stay /\ UNCHANGED draft /\ error' = TRUE

Next == Refine \/ Pin \/ Step(top) \/ Step(bottom) \/ Jump

\* Check the visible range and both boundaries against item counts.
Coherent ==
    /\ IF count = 0 THEN page = 0 ELSE page \in 1..Pages
    /\ top = bottom
    /\ top.current = page /\ top.total = Pages
    /\ top.previous = (page >= 2) /\ top.next = (2 * page < count)
    /\ IF focus \in {FilterFocus, InputFocus} THEN TRUE
       ELSE focus \in 1..count /\ 2 * page - 1 <= focus /\ focus <= 2 * page
    /\ IF focus = InputFocus THEN Pages > 1
       ELSE draft = Restored /\ ~error
    /\ error => draft \notin 1..Pages

Transitions ==
    [][ /\ event' = "filter" => page' = First' /\ focus' = FilterFocus
        /\ event' = "pin" => UNCHANGED count /\ focus' \in 1..count
        /\ event' \in {"prev", "next"} =>
            /\ UNCHANGED count /\ (IF event' = "prev" THEN page' + 1 = page ELSE page' = page + 1)
            /\ focus' = 2 * page' - 1
        /\ event' \in {"edit", "escape"} =>
            /\ UNCHANGED <<count, page>> /\ focus' = InputFocus /\ ~error'
            /\ event' = "escape" => draft' = page
        /\ event' = "submit" =>
            /\ UNCHANGED count
            /\ IF draft > 0 /\ 2 * draft - 1 <= count
               THEN page' = draft /\ focus' = 2 * draft - 1
               ELSE UNCHANGED <<page, draft>> /\ error' /\ focus' = InputFocus
      ]_vars
=============================================================================
