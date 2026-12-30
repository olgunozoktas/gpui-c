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
    {[id |-> Id(r, Slots(w)[s]), row |-> r, column |-> Columns[Slots(w)[s]], slot |-> s]
        : r \in a..(b - 1), s \in DOMAIN Slots(w)}

Init == /\ layout = "off"
        /\ first = 0 /\ limit = 0
        /\ cells = {}

\* Reconcile by ID. A surviving cell can change its displayed slot.
Reconcile(w, a, b) ==
    LET next == Frame(w, a, b)
        kept == {[old EXCEPT !.slot = fresh.slot] :
                  <<old, fresh>> \in {p \in cells \X next : p[1].id = p[2].id}}
        added == {n \in next : n.id \notin {o.id : o \in cells}}
    IN kept \cup added

\* On a disjoint jump each physical row offset and display slot stays
\* occupied. Replace the row and ID while retaining the old column.
RebindCell(old, w, a) ==
    LET r == a + (old.row - first)
    IN [old EXCEPT !.row = r, !.id = Id(r, Slots(w)[old.slot])]

Publish(w, a, b) ==
    LET reuse == /\ layout = w
                 /\ limit - first = b - a
                 /\ (a >= limit \/ b <= first)
    IN /\ layout' = w
       /\ first' = a /\ limit' = b
       /\ cells' = IF reuse THEN {RebindCell(old, w, a) : old \in cells}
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
        /\ \E c \in DOMAIN Columns : Columns[c] = n.column /\ n.id = Id(n.row, c)
========================================================================
