--------------------------- MODULE WebRevision ---------------------------
EXTENDS Naturals

(*
 * Three distinct commits, two independent incremental builds. Zero means
 * absent. Link records the revision of its sampled build input, even if
 * HEAD has since moved. Assume successful atomic link + sidecar writes,
 * trusted metadata, and all non-revision checks passing. No file contents,
 * dirty working trees, compiler behavior or concurrent filesystem writes.
 *)
Variants == {"scalar", "simd128"}
Empty == [v \in Variants |-> 0]

VARIABLES head, input, linked, meta, published

Init ==
    /\ head = 1
    /\ input = Empty
    /\ linked = Empty
    /\ meta = Empty
    /\ published = [revision |-> 0, builds |-> Empty]

Advance ==
    /\ head < 3
    /\ head' = head + 1
    /\ UNCHANGED <<input, linked, meta, published>>

Sample(v) ==
    /\ input' = [input EXCEPT ![v] = head]
    /\ UNCHANGED <<head, linked, meta, published>>

Link(v) ==
    /\ input[v] # 0
    /\ linked' = [linked EXCEPT ![v] = input[v]]
    /\ meta' = [meta EXCEPT ![v] = input[v]]
    /\ UNCHANGED <<head, input, published>>

CanPackage ==
    /\ meta["scalar"] = meta["simd128"]
    /\ meta["scalar"] = head

Package ==
    /\ CanPackage
    /\ published' = [revision |-> head, builds |-> meta]
    /\ UNCHANGED <<head, input, linked, meta>>

Next ==
    \/ Advance
    \/ \E v \in Variants : Sample(v) \/ Link(v)
    \/ Package

SidecarsDescribeLinks == meta = linked

BothLinksRequired ==
    CanPackage <=> (\A v \in Variants : linked[v] = head)

\* Verification of an existing distribution compares its own records.
HistoricalVerification ==
    published.revision # 0 =>
        \A v \in Variants : published.builds[v] = published.revision
=============================================================================
