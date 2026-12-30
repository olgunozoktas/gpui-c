--------------------------- MODULE ThemeHistory ---------------------------
EXTENDS Naturals

\* One document can enter the back-forward cache repeatedly. Other pages
\* can change either store while it is away. Both stores are readable,
\* writes can fail, and cleanup succeeds. Model current-format records
\* only. Rewriting identical contents leaves no observable version change.
\* ThemeSync separately models queued storage notifications.
Themes == {"dark", "light"}
Stored == Themes \cup {"missing", "invalid"}
Empty == <<"none", "none">>
Records == {Empty} \cup (Themes \X Stored)
Read(s) == IF s = "light" THEN "light" ELSE "dark"

VARIABLES local, session, memory, observed, shown, cached
vars == <<local, session, memory, observed, shown, cached>>

Init ==
    /\ local \in Stored
    /\ session \in {Empty} \cup (Themes \X {local})
    /\ memory = Empty /\ observed = Empty
    /\ shown = IF session = Empty THEN Read(local) ELSE session[1]
    /\ cached = FALSE

Forget == memory' = Empty /\ observed' = Empty

Toggle ==
    /\ ~cached
    /\ shown' = IF shown = "dark" THEN "light" ELSE "dark"
    /\ UNCHANGED cached
    /\ \/ /\ local' = shown' /\ session' = Empty /\ Forget
       \/ /\ UNCHANGED local /\ session' = <<shown', local>> /\ Forget
       \/ /\ UNCHANGED <<local, session>>
          /\ memory' = <<shown', local>>
          /\ observed' = session

Leave ==
    /\ ~cached /\ cached' = TRUE
    /\ UNCHANGED <<local, session, memory, observed, shown>>

\* Include session removal and changes to the baseline alone. Any pair
\* can be observed after several changes during one absence.
Away ==
    /\ cached
    /\ local' \in Stored /\ session' \in Records
    /\ UNCHANGED <<memory, observed, shown, cached>>

PageShow ==
    /\ cached /\ cached' = FALSE
    /\ UNCHANGED local
    /\ LET keep == memory # Empty /\ session = observed
           choice == IF keep THEN memory ELSE session
       IN IF choice[2] = local
          THEN /\ shown' = choice[1]
               /\ UNCHANGED session
               /\ IF keep THEN UNCHANGED <<memory, observed>> ELSE Forget
          ELSE /\ shown' = Read(local)
               /\ session' = Empty /\ Forget

Next == Toggle \/ Leave \/ Away \/ PageShow

Settled ==
    /\ memory \in Records /\ observed \in Records /\ session \in Records
    /\ (memory = Empty => observed = Empty)
    /\ (~cached =>
          IF memory # Empty THEN memory = <<shown, local>> /\ observed = session
          ELSE IF session # Empty THEN session = <<shown, local>>
               ELSE shown = Read(local))

\* Check priority against the records before pageshow. A postcondition on
\* the screen alone could miss accidentally deleting a newer session record
\* or retaining stale memory when both choices have the same theme.
ReturnPolicy ==
    /\ UNCHANGED local
    /\ IF session # observed \/ memory = Empty
       THEN /\ memory' = Empty
            /\ IF session \in Themes \X {local}
               THEN UNCHANGED session /\ shown' = session[1]
               ELSE session' = Empty /\ shown' = Read(local)
       ELSE IF memory \in Themes \X {local}
            THEN UNCHANGED <<memory, observed, session, shown>>
            ELSE memory' = Empty /\ session' = Empty /\ shown' = Read(local)

History == [][(cached /\ ~cached') => ReturnPolicy]_vars
=============================================================================
