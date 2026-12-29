------------------------- MODULE NativeAgentQueue -------------------------
EXTENDS Naturals

(*
 * One native UI thread, one presented window, one tracked target ID.
 * "absent" includes replacement by a different ID. Each Paint chooses
 * the target anew, including retyping with unchanged role or actions.
 * "on" and "off" represent set_checked and set_expanded. The bit is a
 * stand-in for widget state, and activations counts callback effects.
 * This model omits pointer input, numeric sliders, tab groups, failed
 * presentations, invalid trees and storage details. Fair Paint assumes
 * the host keeps stepping dirty frames. TLC checks this bounded protocol,
 * not its implementation or the behavior of application callbacks.
 *)
CONSTANT MaxRequests
Kinds == {"absent", "disabled", "button", "disclosure", "checkbox", "switch"}
Requests == {"focus", "click", "on", "off"}
Role(k) == IF k = "disclosure" THEN "button" ELSE k
Mask(k) == CASE k \in {"absent", "disabled"} -> {}
             [] k = "button" -> {"focus", "click"}
             [] k = "disclosure" -> Requests \cup {"expandable"}
             [] OTHER -> Requests \cup {"checkable"}

VARIABLES published, dirty, pending, accepted, applied, dropped, bit, activations
vars == <<published, dirty, pending, accepted, applied, dropped, bit, activations>>
Init == /\ published \in Kinds
        /\ dirty = FALSE
        /\ pending = "empty"
        /\ accepted = 0 /\ applied = 0 /\ dropped = 0
        /\ bit \in BOOLEAN /\ activations = 0

Queue(a) ==
    /\ ~dirty /\ pending = "empty" /\ accepted < MaxRequests
    /\ a \in Mask(published)
    /\ pending' = a /\ dirty' = TRUE /\ accepted' = accepted + 1
    /\ UNCHANGED <<published, applied, dropped, bit, activations>>

Invalidate ==
    /\ ~dirty /\ dirty' = TRUE
    /\ UNCHANGED <<published, pending, accepted, applied, dropped, bit, activations>>

Paint ==
    /\ dirty
    /\ published' \in Kinds
    /\ dirty' = FALSE /\ pending' = "empty" /\ accepted' = accepted
    /\ LET valid == pending # "empty" /\ Role(published) = Role(published')
                    /\ Mask(published) = Mask(published')
           invoke == valid /\ (pending = "click" \/
                        (pending \in {"on","off"} /\ bit # (pending = "on")))
       IN /\ applied' = IF valid THEN applied + 1 ELSE applied
          /\ dropped' = IF ~valid /\ pending # "empty" THEN dropped + 1 ELSE dropped
          /\ activations' = IF invoke THEN activations + 1 ELSE activations
          /\ bit' = IF invoke /\ published' # "button" THEN ~bit ELSE bit

Next == Invalidate \/ Paint \/ (\E a \in Requests : Queue(a))
Spec == Init /\ [][Next]_vars /\ WF_vars(Paint)

TypeInvariant ==
    /\ published \in Kinds /\ dirty \in BOOLEAN /\ bit \in BOOLEAN
    /\ pending \in Requests \cup {"empty"}
    /\ {accepted, applied, dropped, activations} \subseteq 0..MaxRequests
OneOutstanding ==
    /\ accepted = applied + dropped + (IF pending = "empty" THEN 0 ELSE 1)
    /\ pending # "empty" => (dirty /\ pending \in Mask(published))
    /\ activations <= applied

\* Check delivery against target identity, independent of Role and Mask.
Revalidated == [][(applied' > applied) =>
    (pending # "empty" /\ published' = published /\ published' \notin {"disabled","absent"})]_vars
NoSpuriousActivation == [][(pending \in {"focus","empty"} \/ published' # published)
    => UNCHANGED <<bit,activations>>]_vars
DesiredState == [][(pending \in {"on","off"} /\ ~dirty' /\ published' = published)
    => (bit' = (pending = "on") /\ (bit' = bit => activations' = activations))]_vars
EventuallyResolved == (pending # "empty") ~> (pending = "empty")
=============================================================================
