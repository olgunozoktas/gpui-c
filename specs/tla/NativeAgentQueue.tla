------------------------- MODULE NativeAgentQueue -------------------------
EXTENDS Naturals

(*
 * One native UI thread, one presented window, one tracked target ID.
 * "absent" includes replacement by a different ID. Each Paint chooses
 * the target anew, including retyping with unchanged role or actions.
 * "on" and "off" represent set_checked and set_expanded. The bit is a
 * stand-in for widget state, and activations counts callback effects.
 * The host declares the modal ID before dispatch. Zero is background,
 * and two other IDs allow direct switches and changes back before Paint.
 * Paint is atomic, so a callback opening a modal after dispatch is outside
 * the cancellation interval. Target membership in a modal is not modeled.
 * This model omits pointer input, numeric sliders, tab groups, failed
 * presentations, invalid trees and storage details. Fair Paint assumes
 * the host keeps stepping dirty frames. TLC checks this bounded protocol,
 * not its implementation or the behavior of application callbacks.
 *)
CONSTANT MaxRequests
Scopes == 0..2
Kinds == {"absent", "disabled", "button", "disclosure", "checkbox", "switch"}
Requests == {"focus", "click", "on", "off"}
Role(k) == IF k = "disclosure" THEN "button" ELSE k
Mask(k) == CASE k \in {"absent", "disabled"} -> {}
             [] k = "button" -> {"focus", "click"}
             [] k = "disclosure" -> Requests \cup {"expandable"}
             [] OTHER -> Requests \cup {"checkable"}

VARIABLES modal, published, dirty, pending, accepted, applied, dropped, bit, activations
vars == <<modal, published, dirty, pending, accepted, applied, dropped, bit, activations>>
Init == /\ modal = 0
        /\ published \in Kinds
        /\ dirty = FALSE
        /\ pending = "empty"
        /\ accepted = 0 /\ applied = 0 /\ dropped = 0
        /\ bit \in BOOLEAN /\ activations = 0

Queue(a) ==
    /\ ~dirty /\ pending = "empty" /\ accepted < MaxRequests
    /\ a \in Mask(published)
    /\ pending' = a /\ dirty' = TRUE /\ accepted' = accepted + 1
    /\ UNCHANGED <<modal, published, applied, dropped, bit, activations>>

Invalidate ==
    /\ ~dirty /\ dirty' = TRUE
    /\ UNCHANGED <<modal, published, pending, accepted, applied, dropped, bit, activations>>

Declare(m) ==
    IF m = modal THEN UNCHANGED vars
    ELSE /\ modal' = m /\ dirty' = TRUE /\ pending' = "empty"
         /\ dropped' = IF pending = "empty" THEN dropped ELSE dropped + 1
         /\ UNCHANGED <<published, accepted, applied, bit, activations>>

Paint ==
    /\ UNCHANGED modal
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

Next == (\E m \in Scopes : Declare(m)) \/ Invalidate \/ Paint \/ (\E a \in Requests : Queue(a))
Spec == Init /\ [][Next]_vars /\ WF_vars(Paint)

TypeInvariant ==
    /\ modal \in Scopes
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
ModalCancellation == [][(modal' # modal) =>
    (/\ dirty' /\ pending' = "empty"
     /\ dropped' = dropped + (IF pending = "empty" THEN 0 ELSE 1)
     /\ UNCHANGED <<published, accepted, applied, bit, activations>>)]_vars
\* Even returning to the original scope cannot revive a canceled request.
UntilPaint == [][(dirty /\ ~Paint) =>
    (dirty' /\ accepted' = accepted /\ (modal' = modal => pending' = pending))]_vars
StableDelivery == [][(pending # "empty" /\ ~dirty' /\ published' = published)
    => applied' = applied + 1]_vars
EventuallyPainted == dirty ~> ~dirty
EventuallyResolved == (pending # "empty") ~> (pending = "empty")
=============================================================================
