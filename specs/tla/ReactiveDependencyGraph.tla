------------------------- MODULE ReactiveDependencyGraph -------------------------
(*
 * Formal TLA+ specification of GPUI-C Fine-Grained Reactive Dependency Graph
 * and Dirty Flag Propagation across a DAG of entities/views.
 * Enforces: dirty propagation reaches all dependents, clean nodes are never
 * recomputed unnecessarily, and flush converges to a globally clean state.
 *)
EXTENDS Naturals, FiniteSets

CONSTANTS
    NumNodes        \* Nodes 1..NumNodes (DAG: edges only u -> v with u < v)

VARIABLES
    edges,          \* Subset of {<<u, v>> : u < v}
    dirty,          \* [1..NumNodes -> BOOLEAN]
    version         \* [1..NumNodes -> 0..3]

vars == <<edges, dirty, version>>

Nodes == 1..NumNodes
PossibleEdges == {<<u, v>> \in Nodes \X Nodes : u < v}

TypeInvariant ==
    /\ edges \subseteq PossibleEdges
    /\ dirty \in [Nodes -> BOOLEAN]
    /\ version \in [Nodes -> 0..3]

Init ==
    /\ edges = {<<1, 2>>, <<2, 3>>, <<1, 4>>}
    /\ dirty = [n \in Nodes |-> FALSE]
    /\ version = [n \in Nodes |-> 0]

\* Recursive transitive closure (bounded to depth NumNodes for finite DAG)
DirectDeps(S) == {v \in Nodes : \E u \in S : <<u, v>> \in edges}
Reachable(n) ==
    LET s1 == {n} \cup DirectDeps({n})
        s2 == s1 \cup DirectDeps(s1)
        s3 == s2 \cup DirectDeps(s2)
    IN s3

\* Mutate a source node and immediately propagate dirty flag to all transitive dependents
MutateNode(n) ==
    /\ version[n] < 3
    /\ LET affected == Reachable(n) IN
       /\ version' = [version EXCEPT ![n] = @ + 1]
       /\ dirty' = [m \in Nodes |-> IF m \in affected THEN TRUE ELSE dirty[m]]
       /\ UNCHANGED edges

\* Recompute a dirty node ONLY once all its upstream dependencies are clean
RecomputeNode(n) ==
    /\ dirty[n] = TRUE
    /\ \A u \in Nodes : (<<u, n>> \in edges) => ~dirty[u]
    /\ dirty' = [dirty EXCEPT ![n] = FALSE]
    /\ UNCHANGED <<edges, version>>

\* Quiescent fixed point when all bounded mutations finished and graph is clean
Quiescent ==
    /\ \A n \in Nodes : ~dirty[n] /\ version[n] = 3
    /\ UNCHANGED vars

Next ==
    \/ \E n \in Nodes : MutateNode(n)
    \/ \E n \in Nodes : RecomputeNode(n)
    \/ Quiescent

Fairness ==
    \A n \in Nodes : WF_vars(RecomputeNode(n))

Spec == Init /\ [][Next]_vars /\ Fairness

\* SAFETY INVARIANTS
AcyclicEdges ==
    \A e \in edges : e[1] < e[2]

DirtyDownstreamClosed ==
    \* If any upstream node is dirty, all its direct dependents must be dirty
    \A u, v \in Nodes : (<<u, v>> \in edges /\ dirty[u]) => dirty[v]

\* TEMPORAL SAFETY & LIVENESS
TopologicalCleanOrder ==
    [][\A n \in Nodes : (dirty[n] /\ ~dirty'[n]) => (\A u \in Nodes : <<u, n>> \in edges => ~dirty[u])]_vars

AllDirtyEventuallyClean ==
    \A n \in Nodes : dirty[n] ~> ~dirty[n]
=============================================================================
