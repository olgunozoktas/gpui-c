--------------------------- MODULE TaskPosition ---------------------------
\* One lane. Distinct integers stand for object identities, independent of
\* titles and public keys. Appending in every order reaches every possible
\* lane of unique records. Quantify over hints independently of edit history.
EXTENDS Integers, Sequences

CONSTANT Limit
Objects == 1..Limit
Hints == (-1)..(Limit + 1)
VARIABLE rows

\* Slot hints and results are zero-based. TLA+ sequences start at one.
At(i, obj) == IF i \in 0..(Len(rows) - 1) THEN rows[i + 1] = obj ELSE FALSE

RECURSIVE Scan(_, _)
Scan(obj, i) ==
    IF i = Len(rows) THEN -1
    ELSE IF At(i, obj) THEN i ELSE Scan(obj, i + 1)

Position(obj, h) ==
    IF At(h, obj) THEN h
    ELSE IF At(h - 1, obj) THEN h - 1
    ELSE IF At(h + 1, obj) THEN h + 1
    ELSE Scan(obj, 0)

Delete(i) ==
    IF i = -1 THEN rows
    ELSE SubSeq(rows, 1, i) \o SubSeq(rows, i + 2, Len(rows))

Present == {rows[j] : j \in DOMAIN rows}
Init == rows = <<>>
Next ==
    \/ \E obj \in Objects \ Present : rows' = Append(rows, obj)
    \/ \E obj \in Present, h \in Hints : rows' = Delete(Position(obj, h))

\* An extra absent object exercises misses even in a full lane.
Correct ==
    \A obj \in Objects \cup {0}, h \in Hints :
        LET i == Position(obj, h)
        IN /\ IF obj \in Present
              THEN i + 1 \in DOMAIN rows /\ rows[i + 1] = obj
              ELSE i = -1
           /\ Delete(i) = SelectSeq(rows, LAMBDA r : r # obj)
=============================================================================
