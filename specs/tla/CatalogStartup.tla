------------------------- MODULE CatalogStartup -------------------------
(*
 * One page, one representative zoom target, one filter header. Split
 * synchronous preview setup into two steps to check the exposure order.
 * Allow docs to settle at either step or remain pending indefinitely.
 * The header is the only modeled source of displacement. Excludes user
 * filtering, scrolling, CSS geometry, image loading and pointer delivery.
 * Static links remain in the markup throughout.
 *)
VARIABLES modal, previews, docs, header, zoom
vars == <<modal, previews, docs, header, zoom>>

Init ==
    /\ modal \in BOOLEAN
    /\ previews = "pending"
    /\ docs = "pending"
    /\ header = FALSE
    /\ zoom = FALSE

BootFilter ==
    /\ previews = "pending"
    /\ previews' = "filter"
    /\ header' = TRUE
    /\ UNCHANGED <<modal, docs, zoom>>

FinishPreviews ==
    /\ previews = "filter"
    /\ previews' = "ready"
    /\ zoom' = modal
    /\ UNCHANGED <<modal, docs, header>>

FailPreviews ==
    /\ previews = "pending"
    /\ previews' = "failed"
    /\ UNCHANGED <<modal, docs, header, zoom>>

SettleDocs ==
    /\ docs = "pending"
    /\ docs' \in {"ready", "failed"}
    /\ UNCHANGED <<modal, previews, header, zoom>>

Next ==
    \/ BootFilter \/ FinishPreviews \/ FailPreviews \/ SettleDocs
    \/ /\ previews \in {"ready", "failed"}
       /\ docs # "pending"
       /\ UNCHANGED vars

FallbackAndReadiness ==
    /\ header = (previews \in {"filter", "ready"})
    /\ zoom = (previews = "ready" /\ modal)

StableTarget ==
    [][ /\ (~zoom /\ zoom') => header
        /\ zoom => UNCHANGED <<header, zoom>>
        /\ docs # docs' => UNCHANGED <<header, zoom>>
      ]_vars
=========================================================================
