--------------------------- MODULE Win32Paint ---------------------------
EXTENDS Naturals
\* Two abstract row values. Geometry changes invalidate the mapping.
\* Successful GDI calls are atomic. Exposure may fail and request a retry.
CONSTANT Height
Rows == 0..(Height - 1)
Frames == [Rows -> 0..1]
Lost == [i \in Rows |-> 2]
VARIABLES cache, screen, valid, redraw
Init == /\ cache = Lost /\ screen = Lost /\ valid = FALSE /\ redraw = TRUE
Band(frame) ==
    LET changed == {i \in Rows : frame[i] # cache[i]}
    IN IF valid THEN UNION {i..j : i \in changed, j \in changed} ELSE Rows
Present(frame) ==
    /\ cache' = frame
    /\ screen' = [i \in Rows |-> IF i \in Band(frame) THEN frame[i] ELSE screen[i]]
    /\ valid' = TRUE /\ redraw' = FALSE
Expose ==
    /\ valid
    /\ screen' = cache
    /\ UNCHANGED <<cache, valid, redraw>>
Invalidate ==
    /\ screen' = Lost
    /\ valid' = FALSE /\ redraw' = TRUE
    /\ UNCHANGED cache
Next == (\E f \in Frames : Present(f)) \/ Expose \/ Invalidate
Matches == valid => (screen = cache /\ cache \in Frames)
Retry == ~valid => redraw
=========================================================================
