----------------------------- MODULE ModalFocus -----------------------------
EXTENDS Naturals, Sequences

(*
 * One host, background and at most two nested dialogs. Three distinct
 * dialog IDs allow replacement even at maximum depth. Every scope reuses
 * both numeric control IDs. A declaration alone never sets host focus.
 * The host saves the effective opener and supplies its current eligibility
 * on return. Finish combines unblocking and the host's focus decision.
 * The model checks safety at transition boundaries, not render ordering,
 * callback behavior, input queues, or eventual animation completion.
 *)
Dialogs == 1..3
Ids == 1..2
None == 0
Scopes == {0} \cup Dialogs
NoOwner == 4
Reasons == {"enabled", "disabled", "missing"}
Auto == 3
Overrides == {Auto} \cup Ids \cup {None}

VARIABLES stack, saved, raw, owner, fading, reason, override
vars == <<stack, saved, raw, owner, fading, reason, override>>
Depth == Len(stack)
Top == stack[Depth]
Active == IF owner = Top THEN raw ELSE None
Focused(s, i) == s = Top /\ s = owner /\ i = raw /\ i # None

Init ==
    /\ stack = <<0>> /\ saved = <<>>
    /\ raw = None /\ owner = NoOwner /\ fading = FALSE
    /\ reason = "enabled" /\ override = Auto

Assign(i) ==
    /\ raw' = i /\ owner' = IF i = None THEN NoOwner ELSE Top
    /\ UNCHANGED <<stack, saved, fading, reason, override>>

Enter(d) ==
    /\ d \notin {stack[k] : k \in DOMAIN stack}
    /\ \/ /\ Depth < 3
          /\ stack' = Append(stack, d)
          /\ saved' = Append(saved, <<Top, Active>>)
       \/ /\ Depth > 1
          /\ stack' = [stack EXCEPT ![Depth] = d]
          /\ UNCHANGED saved
    \* The original owner may become active again on returning to its ID.
    /\ fading' = FALSE
    /\ UNCHANGED <<raw, owner, reason, override>>

Fade ==
    /\ Depth > 1 /\ fading' = ~fading
    /\ UNCHANGED <<stack, saved, raw, owner, reason, override>>

Finish ==
    /\ fading
    /\ stack' = SubSeq(stack, 1, Depth - 1)
    /\ saved' = SubSeq(saved, 1, Depth - 2)
    /\ fading' = FALSE
    /\ reason' \in Reasons
    /\ override' \in Overrides
    /\ LET opener == saved[Depth - 1]
           parent == stack[Depth - 1]
           valid == opener[1] = parent /\ reason' = "enabled"
       \* Explicit choices are enabled controls or a deliberate clear.
       IN /\ (reason' # "enabled" /\ opener[2] # None => override' # opener[2])
          /\ raw' = CASE override' # Auto -> override'
                      [] valid -> opener[2]
                      [] OTHER -> None
          /\ owner' = IF raw' = None THEN NoOwner ELSE parent

Next == (\E i \in Ids \cup {None} : Assign(i))
        \/ (\E d \in Dialogs : Enter(d)) \/ Fade \/ Finish
Spec == Init /\ [][Next]_vars

StackIntegrity ==
    /\ Depth \in 1..3 /\ stack[1] = 0 /\ Len(saved) = Depth - 1
    /\ \A k \in 2..Depth :
         /\ stack[k] \in Dialogs
         /\ stack[k] \notin {stack[j] : j \in 1..(k-1)}
         /\ saved[k-1] \in {stack[k-1]} \X (Ids \cup {None})
    /\ fading => Depth > 1

ScopedFocus ==
    /\ raw \in Ids \cup {None} /\ owner \in Scopes \cup {NoOwner}
    /\ \A s \in Scopes, i \in Ids :
         Focused(s, i) <=> (s = Top /\ i = Active)

NoInheritance == [][(Top' # Top /\ Depth' >= Depth) =>
    (UNCHANGED <<raw, owner>> /\ (Top' # owner => Active' = None))]_vars
Capture == [][(Depth' > Depth) =>
    saved' = Append(saved, <<Top, Active>>)]_vars
Replacement == [][(Depth' = Depth /\ Top' # Top) =>
    UNCHANGED saved]_vars
StillBlocking == [][(fading' /\ ~fading) =>
    UNCHANGED <<stack, saved, raw, owner>>]_vars
Restored == [][(Depth' < Depth) =>
    ( /\ fading /\ ~fading'
      /\ Top' = saved[Depth-1][1]
      /\ saved' = SubSeq(saved, 1, Depth - 2)
      /\ Active' = raw'
      /\ (override' # Auto => Active' = override')
      /\ (override' = Auto /\ reason' = "enabled" =>
            Active' = saved[Depth-1][2])
      /\ (override' = Auto /\ reason' \in {"missing", "disabled"} =>
            Active' = None))]_vars
=============================================================================
