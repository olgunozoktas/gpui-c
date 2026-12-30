--------------------------- MODULE TableCells ---------------------------
EXTENDS Integers, Sequences, FiniteSets
CONSTANT Rows
VARIABLES layout, first, limit, cells

\* TableSeek checks geometry. Here every half-open row interval is possible.
Indices == 0..(Rows - 1)
Layouts == {"narrow", "compact", "medium", "wide"}
Columns == <<"Record", "Subsystem", "Algorithm", "Status">>
Slots(w) == CASE w = "narrow"  -> <<1, 2>>
              [] w = "compact" -> <<1, 2, 4>>
              [] w = "medium"  -> <<1, 2, 3>>
              [] w = "wide"    -> <<1, 2, 3, 4>>

\* Normalize away the fixed cell namespace. Use logical columns, never slots.
\* Rows are zero-based and c is the one-based logical column number.
RowId(r) == 8 * (r + 2)
Id(r, c) == RowId(r) + c
Reserved == {0, 8} \cup {8 + c : c \in DOMAIN Columns} \cup {RowId(r) : r \in Indices}
AllIds == {Id(r, c) : r \in Indices, c \in DOMAIN Columns}
Frame(w, a, b) ==
    {LET c == Slots(w)[s]
         id == Id(r, c)
     IN [id |-> id, field |-> id % 8, row |-> r, column |-> Columns[c], slot |-> s]
        : r \in a..(b - 1), s \in DOMAIN Slots(w)}

Init == /\ layout = "off"
        /\ first = 0 /\ limit = 0
        /\ cells = {}

\* Reconcile by ID. A surviving cell can change its displayed slot.
ById(w, a, b) ==
    LET next == Frame(w, a, b)
        kept == {[old EXCEPT !.slot = fresh.slot] :
                  <<old, fresh>> \in {p \in cells \X next : p[1].id = p[2].id}}
        added == {n \in next : n.id \notin {o.id : o \in cells}}
    IN kept \cup added

\* Flat index 0 is the table. A header group precedes the data groups.
\* Each group starts with a row node followed by the one-based cell slots.
Reconcile(w, a, b) ==
    IF layout = w /\ a < limit /\ first < b
    THEN LET stride == 1 + Len(Slots(w))
             index(n, base) == 1 + stride * (1 + n.row - base) + n.slot
             delta == a - first
             start == 1 + stride * (1 + IF delta < 0 THEN -delta ELSE 0)
             count == 1 + stride * (1 + b - a)
             oldEnd == 1 + stride * (1 + limit - first) - stride * delta
             stop == IF count < oldEnd THEN count ELSE oldEnd
             \* Check the retained ID and column at their destination position.
             copy(n) ==
                 LET i == index(n, a)
                 IN IF start <= i /\ i < stop
                    THEN LET old == CHOOSE o \in cells : index(o, first) = i + stride * delta
                         IN [old EXCEPT !.row = n.row, !.slot = n.slot]
                    ELSE n
         IN {copy(n) : n \in Frame(w, a, b)}
    ELSE ById(w, a, b)

\* On a disjoint jump each physical row offset and display slot stays
\* occupied. Add the field cached from the old C cell ID to the new C row ID.
RebindCell(old, a) ==
    LET r == a + (old.row - first)
    IN [old EXCEPT !.row = r, !.id = RowId(r) + old.field]

Publish(w, a, b) ==
    LET reuse == /\ layout = w
                 /\ limit - first = b - a
                 /\ (a >= limit \/ b <= first)
    IN /\ layout' = w
       /\ first' = a /\ limit' = b
       /\ cells' = IF reuse THEN {RebindCell(old, a) : old \in cells}
                            ELSE Reconcile(w, a, b)

Next == \/ \E w \in Layouts, a \in 0..Rows :
               \E b \in a..Rows : Publish(w, a, b)
        \/ layout' = "off" /\ first' = 0 /\ limit' = 0 /\ cells' = {}

\* Independent expected column names. Slot three changes meaning at resize.
Expected == CASE layout = "off"     -> <<>>
              [] layout = "narrow"  -> <<"Record", "Subsystem">>
              [] layout = "compact" -> <<"Record", "Subsystem", "Status">>
              [] layout = "medium"  -> <<"Record", "Subsystem", "Algorithm">>
              [] layout = "wide"    -> Columns

UniqueIds ==
    /\ AllIds \intersect Reserved = {}
    /\ Cardinality(AllIds) = Rows * Len(Columns)
    /\ Cardinality({n.id : n \in cells}) = Cardinality(cells)

VisibleOnly ==
    {<<n.row, n.slot>> : n \in cells} =
        {r \in Indices : first <= r /\ r < limit} \X DOMAIN Expected

ColumnIdentity ==
    \A n \in cells :
        /\ n.column = Expected[n.slot]
        /\ n.field = n.id % 8
        /\ n.field \in DOMAIN Columns
        /\ Columns[n.field] = n.column
        /\ n.id = Id(n.row, n.field)
========================================================================
