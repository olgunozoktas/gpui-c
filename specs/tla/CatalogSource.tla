-------------------------- MODULE CatalogSource --------------------------
EXTENDS Naturals, Sequences, FiniteSets

(*
 * Two groups of mixed cards in document order. Model text by all possible
 * match sets. The background is inert during zoom. Excludes text parsing,
 * DOM events, focus and rendering.
 *)
Cards == 1..5
Wasm == {1, 3, 5}
Groups == {1..2, 3..5}
Sources == {"all", "wasm", "native"}

VARIABLES source, matches, visible, groups, count, gallery, position
vars == <<source, matches, visible, groups, count, gallery, position>>
Active == position # 0

Init ==
    /\ source = "all"
    /\ matches = Cards
    /\ visible = Cards
    /\ groups = Groups
    /\ count = Cardinality(Cards)
    /\ gallery = <<>>
    /\ position = 0

Filter ==
    /\ ~Active
    /\ \/ /\ source' \in Sources
          /\ UNCHANGED matches
       \/ /\ matches' \in SUBSET Cards
          /\ UNCHANGED source
    /\ visible' = {i \in matches' :
          source' = "all" \/ source' = (IF i \in Wasm THEN "wasm" ELSE "native")}
    /\ groups' = {g \in Groups : g \cap visible' # {}}
    /\ count' = Cardinality(visible')
    /\ UNCHANGED <<gallery, position>>

Open ==
    /\ ~Active
    /\ gallery' = SelectSeq(<<1, 3, 5>>, LAMBDA i : i \in visible)
    /\ position' \in DOMAIN gallery'
    /\ UNCHANGED <<source, matches, visible, groups, count>>

Step(delta) ==
    /\ Active
    /\ Len(gallery) > 1
    /\ position' = 1 + ((position - 1 + delta) % Len(gallery))
    /\ UNCHANGED <<source, matches, visible, groups, count, gallery>>

Close ==
    /\ Active
    /\ gallery' = <<>>
    /\ position' = 0
    /\ UNCHANGED <<source, matches, visible, groups, count>>

Next == Filter \/ Open \/ Step(1) \/ Step(Len(gallery) - 1) \/ Close

Expected == CASE source = "all" -> matches
              [] source = "wasm" -> matches \cap Wasm
              [] source = "native" -> matches \ Wasm

Consistent ==
    /\ visible = Expected
    /\ count = Cardinality(Expected)
    /\ groups = {g \in Groups : \E i \in g : i \in Expected}
    /\ IF Active
       THEN /\ gallery = SelectSeq(<<1, 2, 3, 4, 5>>, LAMBDA i : i \in Expected \cap Wasm)
            /\ position \in DOMAIN gallery
            /\ (ENABLED Step(1)) = (Len(gallery) > 1)
       ELSE /\ gallery = <<>>
            /\ (ENABLED Open) = (Expected \cap Wasm # {})

Wrap ==
    [][ Active =>
        /\ (Step(1) => position' = IF position = Len(gallery) THEN 1 ELSE position + 1)
        /\ (Step(Len(gallery) - 1) =>
              position' = IF position = 1 THEN Len(gallery) ELSE position - 1)
      ]_vars
=========================================================================
