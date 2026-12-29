----------------------------- MODULE TaskBoard -----------------------------
\* One mounted board, at most three distinct keys issued over its lifetime.
\* Two valid title classes permit edits and duplicate titles. Zero represents
\* any invalid draft. Ordering, input parsing, focus and DOM are out of scope.
EXTENDS Naturals, FiniteSets

Keys == 1..3
Columns == {"todo", "doing", "done"}
Titles == {1, 2}
Cards == [key : Keys, column : Columns, title : Titles]
Ids(rows) == {r.key : r \in rows}
ExceptKey(rows, k) == {r \in rows : r.key # k}

VARIABLES board, issued, removed, mode, target, column, draft, error, event
editor == <<mode, target, column, draft, error>>
vars == <<board, issued, removed, editor, event>>
Idle == mode = "idle" /\ target = 0 /\ column = "todo" /\ draft = 0 /\ error = FALSE
Close == mode' = "idle" /\ target' = 0 /\ column' = "todo" /\ draft' = 0 /\ error' = FALSE

Init ==
    /\ board = {} /\ issued = 0 /\ removed = {}
    /\ Idle /\ event = "init"

Add ==
    /\ issued < Cardinality(Keys)
    /\ event' = "add"
    /\ mode' = "new" /\ target' = issued + 1
    /\ column' \in Columns /\ draft' = 0 /\ error' = FALSE
    /\ UNCHANGED <<board, issued, removed>>

Edit(r) ==
    /\ event' = "edit"
    /\ mode' = "edit" /\ target' = r.key /\ column' = r.column
    /\ draft' = r.title /\ error' = FALSE
    /\ UNCHANGED <<board, issued, removed>>

Move(r) ==
    /\ event' = "move"
    /\ \E c \in Columns \ {r.column} :
           board' = (board \ {r}) \cup {[r EXCEPT !.column = c]}
    /\ UNCHANGED <<issued, removed, editor>>

Delete(r) ==
    /\ event' = "delete"
    /\ board' = board \ {r} /\ removed' = {r}
    /\ UNCHANGED <<issued, editor>>

Undo ==
    /\ removed # {} /\ event' = "undo"
    /\ board' = board \cup removed /\ removed' = {}
    /\ UNCHANGED <<issued, editor>>

TypeTitle ==
    /\ event' = "type" /\ draft' \in Titles \cup {0} /\ error' = FALSE
    /\ UNCHANGED <<board, issued, removed, mode, target, column>>

Cancel ==
    /\ event' = "cancel" /\ Close
    /\ UNCHANGED <<board, issued, removed>>

Save ==
    /\ event' = "save" /\ UNCHANGED removed
    /\ IF draft = 0
       THEN /\ error' = TRUE
            /\ UNCHANGED <<board, issued, mode, target, column, draft>>
       ELSE /\ board' = ExceptKey(board, target) \cup
                       {[key |-> target, column |-> column, title |-> draft]}
            /\ issued' = IF mode = "new" THEN issued + 1 ELSE issued
            /\ Close

Next ==
    IF mode = "idle"
    THEN Add \/ Undo \/ (\E r \in board : Edit(r) \/ Move(r) \/ Delete(r))
    ELSE TypeTitle \/ Cancel \/ Save

Coherent ==
    /\ issued \in 0..3
    /\ board \cup removed \subseteq Cards
    /\ Ids(board \cup removed) \subseteq 1..issued
    /\ Cardinality(board) = Cardinality(Ids(board))
    /\ Cardinality(removed) <= 1
    /\ Ids(board) \cap Ids(removed) = {}
    /\ mode \in {"idle", "new", "edit"}
    /\ mode = "idle" => Idle
    /\ mode = "new" => target \in Keys \ 1..issued
    /\ mode = "edit" => \E r \in board : target = r.key /\ column = r.column
    /\ error => draft = 0 /\ mode # "idle"

Transitions ==
    [][ /\ mode # "idle" => event' \in {"type", "cancel", "save"}
        /\ event' \notin {"delete", "undo"} => UNCHANGED removed
        /\ event' \notin {"save", "delete", "move", "undo"} => UNCHANGED board
        /\ event' = "cancel" => Close
        /\ event' = "edit" => [key |-> target', column |-> column', title |-> draft'] \in board
        /\ event' # "save" => UNCHANGED issued
        /\ event' = "save" =>
            IF draft \in Titles
            THEN /\ Close
                 /\ [key |-> target, column |-> column, title |-> draft] \in board'
                 /\ ExceptKey(board', target) = ExceptKey(board, target)
                 /\ Ids(board') = Ids(board) \cup {target}
            ELSE /\ UNCHANGED <<board, issued, mode, target, column, draft>>
                 /\ error'
        /\ event' = "move" =>
            /\ Ids(board') = Ids(board)
            /\ Cardinality(board \ board') = 1
            /\ \A r \in board : \E s \in board' : r.key = s.key /\ r.title = s.title
        /\ event' = "delete" =>
            /\ Cardinality(removed') = 1
            /\ board = board' \cup removed'
        /\ event' = "undo" =>
            /\ removed' = {} /\ board' \ board = removed
            /\ board \subseteq board'
      ]_vars
=============================================================================
