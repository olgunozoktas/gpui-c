--------------------------- MODULE X11Present ---------------------------
EXTENDS Naturals
\* Fixed size, two possible contents per row. Successful uploads are atomic.
\* Exposure invalidates the visible contents but preserves the client cache.
CONSTANT Height
Rows == 0..(Height - 1)
Frames == [Rows -> 0..1]
Unknown == [r \in Rows |-> 2]

VARIABLES cache, screen, refresh, required, sent

Init ==
    /\ cache = Unknown
    /\ screen = Unknown
    /\ refresh = TRUE
    /\ required = {}
    /\ sent = {}

Expose ==
    /\ screen' = Unknown
    /\ refresh' = TRUE
    /\ UNCHANGED <<cache, required, sent>>

Band(changed) ==
    IF changed = {} THEN {}
    ELSE LET first == CHOOSE i \in changed : \A j \in changed : i <= j
             last  == CHOOSE i \in changed : \A j \in changed : j <= i
         IN first..last

Present(frame) ==
    LET changed == {r \in Rows : frame[r] # cache[r]}
        upload == IF refresh THEN Rows ELSE Band(changed)
    IN /\ required' = {r \in Rows : frame[r] # screen[r]}
       /\ sent' = upload
       /\ screen' = [r \in Rows |-> IF r \in upload THEN frame[r] ELSE screen[r]]
       /\ cache' = frame
       /\ refresh' = FALSE

\* Poll restores the cached image before an optional application paint.
Next == IF refresh /\ cache # Unknown THEN Present(cache)
        ELSE Expose \/ (\E frame \in Frames : Present(frame))

VisibleFrame == ~refresh => screen = cache
\* The smallest contiguous cover of the actual mismatches is empty for a
\* repeat frame and includes every row after initialization or exposure.
ExactBand == sent = UNION {i..j : i \in required, j \in required}
=============================================================================
