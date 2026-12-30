--------------------------- MODULE ReportFinder ---------------------------
\* One page lifetime. Each representative report has a distinct tab.
\* Abstract matching by its result set and the first live request by started.
\* LabStartup covers asynchronous loading after that request.
Reports == {"kit", "web"}
Tabs == Reports \cup {"live"}
VARIABLES tab, results, started
vars == <<tab, results, started>>

Init ==
    /\ tab \in Reports
    /\ results = {}
    /\ started = FALSE

Search(matches) ==
    /\ results' = matches
    /\ UNCHANGED <<tab, started>>

Escape ==
    /\ results' = {}
    /\ UNCHANGED <<tab, started>>

Select(t) ==
    /\ tab' = t
    /\ results' = {}
    /\ started' = (started \/ t = "live")

Open(t) == t \in results /\ Select(t)
Next ==
    \/ \E matches \in SUBSET Reports : Search(matches)
    \/ Escape
    \/ \E t \in Reports : Open(t)
    \/ \E t \in Tabs : Select(t)

ValidState ==
    /\ tab \in Tabs
    /\ results \subseteq Reports
    /\ started \in BOOLEAN
    /\ tab = "live" => started

CheckStep ==
    /\ \A matches \in SUBSET Reports : Search(matches) => UNCHANGED <<tab, started>>
    /\ Escape => (results' = {} /\ UNCHANGED <<tab, started>>)
    /\ \A t \in Reports : Open(t) =>
           (tab' = t /\ results' = {} /\ UNCHANGED started)
    /\ (~started /\ started') => Select("live")

FinderBehavior == [][CheckStep]_vars
==========================================================================
