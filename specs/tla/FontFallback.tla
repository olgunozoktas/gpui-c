------------------------- MODULE FontFallback -------------------------
EXTENDS Naturals
(*
 * One engine, two one-character runs, two exact sizes. Face A swaps
 * the glyph IDs used by the masks. Face B reuses their numbers with
 * different bitmaps. A ghost epoch detects surviving entries even on
 * same-face reload. Cache values stand for atlas entries. Abstract away
 * atlas capacity, allocation, shaping internals and pixel contents.
 *)
Chars == {65, 66}
Sizes == {14, 16}
Glyph(f, c) == IF f = "A" THEN 131 - c ELSE c
Keys == Chars \X Sizes
Empty == [k \in Keys |-> <<>>]
Cold == [g \in Chars |-> 0]

VARIABLES face, epoch, shapes, glyphs, low
vars == <<face, epoch, shapes, glyphs, low>>
Entry(g, s) == <<face, epoch, g, s>>

Clear ==
    /\ shapes' = Empty
    /\ glyphs' = Empty
    /\ low' = Cold

Init ==
    /\ face = "masks"
    /\ epoch = 0
    /\ shapes = Empty /\ glyphs = Empty /\ low = Cold

Load ==
    \* Discovery failure precedes teardown. FT_New_Face failure follows it.
    \/ UNCHANGED vars
    \/ /\ face' \in {"A", "B", "masks"}
       /\ epoch' = 1 - epoch
       /\ Clear

Shape(c, s) ==
    LET g == Glyph(face, c)
        k == <<g, s>>
        hit == low[g] = s
        value == IF hit THEN glyphs[<<g, low[g]>>]
                 ELSE IF glyphs[k] # <<>> THEN glyphs[k]
                 ELSE Entry(g, s)
    IN /\ UNCHANGED <<face, epoch>>
       /\ IF shapes[<<c, s>>] # <<>>
          THEN UNCHANGED <<shapes, glyphs, low>>
          ELSE /\ shapes' = [shapes EXCEPT ![<<c, s>>] = value]
               /\ glyphs' = [glyphs EXCEPT ![k] = value]
               /\ low' = [low EXCEPT ![g] = s]

\* Arena reset drops shaped runs independently of the glyph atlas.
ResetShapes ==
    /\ shapes' = Empty
    /\ UNCHANGED <<face, epoch, glyphs, low>>

Next == ResetShapes \/ Load \/ \E c \in Chars, s \in Sizes : Shape(c, s)

CurrentGlyphs ==
    \A k \in Keys : glyphs[k] = <<>> \/ glyphs[k] = Entry(k[1], k[2])
CurrentLow ==
    \A g \in Chars : low[g] # 0 => glyphs[<<g, low[g]>>] = Entry(g, low[g])
CurrentShapes ==
    \A k \in Keys : shapes[k] = <<>> \/ shapes[k] = Entry(Glyph(face, k[1]), k[2])
=======================================================================
