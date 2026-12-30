--------------------------- MODULE TableSeek ---------------------------
EXTENDS Integers
CONSTANTS Rows, Height
VARIABLES viewport, offset, target

Total == Rows * Height
Indices == 0..(Rows - 1)
Viewports == 1..(Total + 1)
Limit(v) == IF v < Total THEN Total - v ELSE 0
Clamp(p, v) == IF p < 0 THEN 0 ELSE IF p > Limit(v) THEN Limit(v) ELSE p

\* Rows is a sentinel when the last action was not a direct seek.
Init == /\ viewport \in Viewports
        /\ offset = 0
        /\ target = Rows

Seek(i) == /\ UNCHANGED viewport
           /\ offset' = Clamp(i * Height, viewport)
           /\ target' = i

Scroll(delta) == /\ UNCHANGED viewport
                 /\ offset' = Clamp(offset + delta, viewport)
                 /\ target' = Rows

Resize(v) == /\ viewport' = v
             /\ offset' = Clamp(offset, v)
             /\ target' = Rows

Next == \/ \E i \in Indices : Seek(i)
        \/ \E delta \in (-Total)..Total : Scroll(delta)
        \/ \E v \in Viewports : Resize(v)

First == offset \div Height
End == IF offset + viewport >= Total THEN Rows
       ELSE (offset + viewport + Height - 1) \div Height

Bounds == /\ offset \in 0..Limit(viewport)
          /\ 0 <= First /\ First < End /\ End <= Rows
          /\ offset = Limit(viewport) => End = Rows

\* Check the half-open range against geometric overlap, including partial rows.
Visible == \A i \in Indices :
             (First <= i /\ i < End) <=>
             (i * Height < offset + viewport /\ (i + 1) * Height > offset)

SeekPosition == target # Rows =>
                /\ First <= target /\ target < End
                /\ IF target * Height + viewport <= Total
                      THEN offset = target * Height
                      ELSE offset = Limit(viewport)
                /\ target = Rows - 1 => End = Rows
========================================================================
