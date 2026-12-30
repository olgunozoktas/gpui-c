-------------------------- MODULE TileStores --------------------------
EXTENDS Naturals

\* One tile row, word indices. Odd strides and clipped lengths are allowed.
\* Model source selection, not arithmetic inside the unchanged blend path.
VARIABLES stride, row, width, lanes, clear, alpha
vars == <<stride, row, width, lanes, clear, alpha>>
Tile == 64
Start == row * stride
Fast == width = Tile /\ (clear \/ alpha = 255)
Stores == {Start + lanes * j + k : j \in 0..(Tile \div lanes - 1), k \in 0..(lanes-1)}
Expected == Start..(Start + width - 1)
Written == IF Fast THEN Stores ELSE Expected

Init ==
    /\ stride \in {63, 64, 65, 127, 128, 129}
    /\ row \in 0..3
    /\ width \in 1..Tile
    /\ width <= stride
    /\ lanes \in {2, 4}
    /\ clear \in BOOLEAN
    /\ alpha \in {0, 1, 127, 254, 255}

Next == UNCHANGED vars
NoOverrun == Written = Expected /\ Written \subseteq Start..(Start + stride - 1)
KeepBlend == (~clear /\ alpha < 255) => ~Fast
=============================================================================
