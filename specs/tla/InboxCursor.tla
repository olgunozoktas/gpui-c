---------------------------- MODULE InboxCursor ----------------------------
\* Zero-based source offsets, fixed source order, every initial read pattern.
\* All view is abstracted to resetting the cursor. Inbox.tla covers its pages.
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS Count, Size
ASSUME Count \in Nat /\ Size \in Nat /\ Size > 0
Source == [i \in 1..Count |-> i - 1]
Offsets == 0..(Count - 1)

VARIABLES unread, starts, page
Init ==
    /\ unread \in SUBSET Offsets
    /\ starts = <<0>>
    /\ page = 0

Start == starts[Len(starts)]
Scan(flags) == SelectSeq(Source, LAMBDA i : i >= Start /\ i \in flags)
Remaining == Scan(unread)
Visible == SubSeq(Remaining, 1, IF Len(Remaining) < Size THEN Len(Remaining) ELSE Size)
Pop == SubSeq(starts, 1, Len(starts) - 1)

Forward ==
    /\ Len(Remaining) > Size
    /\ starts' = Append(starts, Visible[Len(Visible)] + 1)
    /\ page' = page + 1
    /\ UNCHANGED unread

Back ==
    /\ Len(starts) > 1
    /\ starts' = Pop
    /\ page' = page - 1
    /\ UNCHANGED unread

MarkRead ==
    /\ \E j \in DOMAIN Visible : unread' = unread \ {Visible[j]}
    /\ starts' = IF Len(Scan(unread')) = 0 /\ Len(starts) > 1 THEN Pop
                 ELSE IF Visible[1] \notin unread'
                 THEN [starts EXCEPT ![Len(starts)] = Visible[1] + 1]
                 ELSE starts
    /\ page' = IF page > 0 /\ Cardinality(unread') <= page * Size THEN page - 1 ELSE page

Reset ==
    /\ starts' = <<0>>
    /\ page' = 0
    /\ (UNCHANGED unread \/ unread' = {})

Next == Forward \/ Back \/ MarkRead \/ Reset

\* Each saved boundary must still follow exactly j complete pages.
Rank(i) == Cardinality({k \in unread : k < i})
CursorCorrect ==
    /\ unread \subseteq Offsets
    /\ Len(starts) = page + 1
    /\ Rank(starts[1]) = 0
    /\ \A j \in 1..page :
        /\ starts[j + 1] > starts[j]
        /\ Rank(starts[j + 1]) = j * Size
    /\ page = 0 \/ page * Size < Cardinality(unread)
    /\ (Len(Remaining) > Size) = ((page + 1) * Size < Cardinality(unread))
    /\ \A j \in 1..Size :
        LET r == page * Size + j - 1
        IN IF r < Cardinality(unread)
           THEN /\ j \in DOMAIN Visible
                /\ Visible[j] \in unread
                /\ Rank(Visible[j]) = r
           ELSE j \notin DOMAIN Visible
=============================================================================
