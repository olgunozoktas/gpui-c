--------------------------- MODULE ThemeHistory ---------------------------
EXTENDS Naturals

\* One document can enter the back-forward cache repeatedly. Other pages
\* can change either store while it is away. Both stores are readable,
\* writes can fail, and cleanup succeeds. ThemeSync models notifications.
\* Revision 0 includes legacy choices with a baseline. Allow two writes
\* (dark -> light -> dark) without rollover. Exclude removal followed by
\* recreation while an old observation survives. No cross-tab counter.
CONSTANT MaxRevision
Themes == {"dark", "light"}
Stored == Themes \cup {"missing", "invalid"}
Empty == <<"none", "none">>
Choices == Themes \X Stored
Absent == <<Empty, 0>>
Records == {Absent} \cup (Choices \X (0..MaxRevision))
Read(s) == IF s = "light" THEN "light" ELSE "dark"

VARIABLES local, session, memory, observed, shown, cached, superseded
vars == <<local, session, memory, observed, shown, cached, superseded>>
payload == session[1]
revision == session[2]

\* superseded is a history witness used only by the checks. It tracks
\* writes independently of the comparison performed by PageShow.
Init ==
    /\ local \in Stored
    /\ session \in {Absent} \cup ((Themes \X {local}) \X {0})
    /\ memory = Empty /\ observed = Absent /\ superseded = FALSE
    /\ shown = IF session = Absent THEN Read(local) ELSE payload[1]
    /\ cached = FALSE

Forget == memory' = Empty /\ observed' = Absent

Write(choice) ==
    /\ revision < MaxRevision
    /\ session' = <<choice, revision + 1>>

Toggle ==
    /\ ~cached
    /\ shown' = IF shown = "dark" THEN "light" ELSE "dark"
    /\ UNCHANGED <<cached, superseded>>
    /\ \/ /\ local' = shown' /\ session' = Absent /\ Forget
       \/ /\ UNCHANGED local /\ Write(<<shown', local>>) /\ Forget
       \/ /\ UNCHANGED <<local, session>>
          /\ memory' = <<shown', local>>
          /\ observed' = session

Leave ==
    /\ ~cached /\ cached' = TRUE
    /\ UNCHANGED <<local, session, memory, observed, shown, superseded>>

Away ==
    /\ cached
    /\ UNCHANGED <<memory, observed, shown, cached>>
    /\ \/ /\ local' \in Stored
          /\ UNCHANGED <<session, superseded>>
       \/ /\ UNCHANGED local
          /\ session # Absent \/ observed = Absent
          /\ \E t \in Themes : Write(<<t, local>>)
          /\ superseded' = (memory # Empty)
       \/ /\ UNCHANGED local
          /\ session' = Absent
          /\ superseded' = (observed # Absent)

PageShow ==
    /\ cached /\ cached' = FALSE
    /\ superseded' = FALSE
    /\ UNCHANGED local
    /\ LET keep == memory # Empty /\ session = observed
           choice == IF keep THEN memory ELSE payload
       IN IF choice[2] = local
          THEN /\ shown' = choice[1]
               /\ UNCHANGED session
               /\ IF keep THEN UNCHANGED <<memory, observed>> ELSE Forget
          ELSE /\ shown' = Read(local)
               /\ session' = Absent /\ Forget

Next == Toggle \/ Leave \/ Away \/ PageShow

Settled ==
    /\ memory \in Choices \cup {Empty} /\ observed \in Records /\ session \in Records
    /\ (memory = Empty => observed = Absent)
    /\ (~cached =>
          IF memory # Empty THEN memory = <<shown, local>> /\ observed = session
          ELSE IF session # Absent THEN payload = <<shown, local>>
               ELSE shown = Read(local))

\* A visible theme alone cannot show whether stale memory was discarded.
ReturnPolicy ==
    /\ UNCHANGED local
    /\ IF superseded \/ memory = Empty
       THEN /\ memory' = Empty
            /\ IF payload \in Themes \X {local}
               THEN UNCHANGED session /\ shown' = payload[1]
               ELSE session' = Absent /\ shown' = Read(local)
       ELSE IF memory \in Themes \X {local}
            THEN UNCHANGED <<memory, observed, session, shown>>
            ELSE memory' = Empty /\ session' = Absent /\ shown' = Read(local)

History == [][(cached /\ ~cached') => ReturnPolicy]_vars
=============================================================================
