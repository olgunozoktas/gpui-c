--------------------------- MODULE PointerIdle ---------------------------
EXTENDS Naturals

\* One window. Two points per hit class (background and two controls).
\* The fallback scene can distinguish every point. Hit testing, pixels,
\* event delivery and the animation clock are outside this abstraction.
Points == 0..5
Hit(p) == p \div 2
None == 6

VARIABLES stable, pos, down, click, dirty, anim, painted, owed
vars == <<stable, pos, down, click, dirty, anim, painted, owed>>

View(p) == <<stable, IF stable THEN Hit(p) ELSE p, down>>
Scheduled == dirty \/ anim

\* Start after a clean paint. The ghost bit owed tracks work that cannot
\* be inferred from the current view (e.g. down and up before a frame).
Init ==
    /\ stable \in BOOLEAN
    /\ pos \in Points
    /\ down = FALSE
    /\ click = None
    /\ dirty = FALSE
    /\ anim = FALSE
    /\ painted = View(pos)
    /\ owed = FALSE

Pointer(p, held, clicked) ==
    /\ pos' = p
    /\ down' = held
    /\ click' = IF clicked THEN p ELSE click
    /\ LET redundant == stable /\ ~dirty /\ ~down /\ ~held /\ ~clicked
                         /\ click = None /\ Hit(pos) = Hit(p)
       IN dirty' = (dirty \/ ~redundant)
    /\ owed' = (owed \/ down \/ held \/ clicked \/ ~stable \/ View(p) # View(pos))
    /\ UNCHANGED <<stable, anim, painted>>

\* Other invalidations include focus, resize and property changes.
Invalidate ==
    /\ dirty' = TRUE
    /\ owed' = TRUE
    /\ UNCHANGED <<stable, pos, down, click, anim, painted>>

ChangeScene ==
    /\ stable' = ~stable
    /\ click' = None
    /\ dirty' = TRUE
    /\ owed' = TRUE
    /\ UNCHANGED <<pos, down, anim, painted>>

StartAnimation ==
    /\ anim' = TRUE
    /\ UNCHANGED <<stable, pos, down, click, dirty, painted, owed>>

Paint ==
    /\ Scheduled
    /\ painted' = View(IF click = None THEN pos ELSE click)
    /\ click' = None
    /\ dirty' = (click # None)
    /\ owed' = (click # None)
    /\ anim' \in {FALSE, anim}
    /\ UNCHANGED <<stable, pos, down>>

Next ==
    \/ \E p \in Points, held, clicked \in BOOLEAN : Pointer(p, held, clicked)
    \/ Invalidate
    \/ ChangeScene
    \/ StartAnimation
    \/ Paint

\* Whenever the optimized renderer sleeps, an unconditional redraw
\* would have the same abstract output and no pending input to consume.
SafeIdle == ~Scheduled => (painted = View(pos) /\ click = None /\ ~owed)
WorkPreserved == (owed = dirty) /\ (click # None => dirty)
=============================================================================
