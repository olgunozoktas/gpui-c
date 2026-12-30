---------------------------- MODULE DocsSearch ----------------------------
\* A single shared index fetch. Queries stand for ranked results, including
\* changed order, a removed hit, no matches, and an empty input.
Hits == {"a", "b"}
Queries == {"", "miss", "both", "reverse", "one"}
Rank(q) == CASE q = "both" -> <<"a", "b">>
             [] q = "reverse" -> <<"b", "a">>
             [] q = "one" -> <<"a">>
             [] OTHER -> <<>>
Members(xs) == {xs[i] : i \in DOMAIN xs}

VARIABLES query, index, focus, dismissed, visible, expanded, rows, destination
vars == <<query, index, focus, dismissed, visible, expanded, rows, destination>>

Init ==
    /\ query = "" /\ index = "cold" /\ focus = "outside"
    /\ dismissed = FALSE /\ visible = FALSE /\ expanded = FALSE /\ rows = <<>>
    /\ destination = ""

\* Hidden DOM links may survive dismissal. Loading, error and miss messages
\* are visible panels with no actionable links.
Display(show) ==
    /\ visible' = show /\ expanded' = show
    /\ rows' = IF ~show THEN rows ELSE IF index' = "ready" THEN Rank(query') ELSE <<>>
    /\ destination' = ""

\* Refocus, edit, or reopen. A failed fetch can be retried, and typing
\* during a pending request never starts a second one.
Input(q) ==
    /\ query' = q /\ focus' = "input" /\ dismissed' = FALSE
    /\ index' = IF index = "ready" THEN index ELSE "loading"
    /\ Display(q # "")

Finish ==
    /\ index = "loading" /\ index' \in {"ready", "failed"}
    /\ UNCHANGED <<query, focus, dismissed>>
    /\ Display(focus = "input" /\ ~dismissed /\ query # "")

Dismiss ==
    /\ focus # "outside"
    /\ focus' \in {"input", "outside"} /\ dismissed' = TRUE
    /\ UNCHANGED <<query, index>>
    /\ Display(FALSE)

\* Abstract arrows, Home, End and return to the input by reachable focus.
Move ==
    /\ visible /\ rows # <<>>
    /\ focus' \in Members(rows) \cup {"input"}
    /\ destination' = ""
    /\ UNCHANGED <<query, index, dismissed, visible, expanded, rows>>

\* A cached link can be targeted even after a query change. Enter on the
\* input uses just the first rendered hit and never queues an action.
Activate(target) ==
    /\ destination' = IF visible /\ target \in Members(rows) THEN target ELSE ""
    /\ IF destination' = ""
       THEN UNCHANGED <<focus, dismissed, visible, expanded>>
       ELSE /\ focus' = "outside" /\ dismissed' = TRUE
            /\ visible' = FALSE /\ expanded' = FALSE
    /\ UNCHANGED <<query, index, rows>>

Enter ==
    /\ focus # "outside"
    /\ Activate(IF focus # "input" THEN focus ELSE IF rows = <<>> THEN "" ELSE rows[1])

Next == (\E q \in Queries : Input(q)) \/ Finish \/ Dismiss \/ Move \/ Enter
        \/ (\E hit \in Hits : Activate(hit))

Panel ==
    /\ visible = (focus # "outside" /\ query # "" /\ ~dismissed)
    /\ expanded = visible
    /\ (visible => rows = (IF index = "ready" THEN Rank(query) ELSE <<>>))
    /\ (focus \in Hits => (visible /\ focus \in Members(rows)))

RetryAvailable ==
    index = "failed" => ENABLED (Input(query) /\ index' = "loading")

SafeNavigation ==
    [][ destination' # "" => (visible /\ index = "ready" /\
        destination' \in Members(Rank(query)) /\ ~visible') ]_vars

Completion ==
    [][ index = "loading" /\ index' # "loading" =>
        (UNCHANGED <<focus, visible, query>> /\ destination' = "") ]_vars
=============================================================================
