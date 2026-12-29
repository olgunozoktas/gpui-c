-------------------------- MODULE InboxRequest --------------------------
EXTENDS Naturals

\* One mount, starting with the initial page read. Each request has a
\* fresh number. The displayed snapshot is identified by its producer.
CONSTANT Limit
ASSUME Limit \in Nat /\ Limit > 0
VARIABLES latest, phase, outstanding, aborted, snapshot, buttons
vars == <<latest, phase, outstanding, aborted, snapshot, buttons>>
Pending == {"reading", "writing"}

\* Abstract row IDs only. Nonempty pages reuse key 0 and have one
\* request-specific key. Every third page is empty. Values identify the
\* generation of the button, including when a key is reused.
PageKeys(i) == IF i % 3 = 0 THEN {} ELSE {0, i}
NoButtons == [k \in {} |-> 0]

Init ==
    /\ latest = 1 /\ phase = "reading"
    /\ outstanding = {1} /\ aborted = {} /\ snapshot = 0
    /\ buttons = NoButtons

Start(kind) ==
    /\ latest < Limit
    /\ IF kind = "writing" THEN phase = "ready"
       ELSE phase \in {"reading", "ready", "error"}
    /\ latest' = latest + 1
    /\ phase' = kind
    /\ outstanding' = outstanding \cup {latest'}
    /\ aborted' = IF phase = "reading" THEN aborted \cup {latest} ELSE aborted
    /\ snapshot' = 0
    /\ buttons' = NoButtons

\* Even after abort, a host may fulfill or reject its promise. A malformed
\* response has the same effect as rejection. Hide rows until a new result is ready.
Finish(i, ok) ==
    /\ outstanding' = outstanding \ {i}
    /\ IF i = latest /\ phase # "destroyed"
       THEN /\ phase' = IF ok THEN "ready" ELSE "error"
            /\ snapshot' = IF ok THEN i ELSE 0
            /\ buttons' = IF ok THEN [k \in PageKeys(i) |-> i] ELSE NoButtons
       ELSE UNCHANGED <<phase, snapshot, buttons>>
    /\ UNCHANGED <<latest, aborted>>

Destroy ==
    /\ phase # "destroyed"
    /\ phase' = "destroyed"
    /\ aborted' = aborted \cup outstanding
    /\ UNCHANGED <<latest, outstanding>>
    /\ snapshot' = 0
    /\ buttons' = NoButtons

Next ==
    \/ \E kind \in Pending : Start(kind)
    \/ \E i \in outstanding, ok \in BOOLEAN : Finish(i, ok)
    \/ Destroy
    \/ phase = "destroyed" /\ outstanding = {} /\ UNCHANGED vars

Ownership ==
    /\ latest \in 1..Limit
    /\ outstanding \cup aborted \subseteq 1..latest
    /\ outstanding \ aborted = IF phase \in Pending THEN {latest} ELSE {}
    /\ snapshot \in 0..latest
    /\ snapshot \notin (outstanding \cup aborted)
    /\ phase = "ready" => snapshot = latest
    /\ phase # "ready" => snapshot = 0
    /\ DOMAIN buttons = IF phase = "ready" THEN PageKeys(latest) ELSE {}
    /\ \A k \in DOMAIN buttons : buttons[k] = snapshot

SafeStep ==
    /\ latest' # latest =>
        /\ latest' = latest + 1
        /\ phase \notin {"writing", "destroyed"}
        /\ phase' = "writing" => phase = "ready"
        /\ phase \in {"error", "reading"} => phase' = "reading"
    /\ (outstanding \ outstanding') \cap aborted # {} =>
        UNCHANGED <<latest, phase, snapshot, aborted>>
    /\ latest \in (outstanding \ outstanding') \ aborted =>
        \/ phase' = "ready" /\ snapshot' = latest
        \/ phase' = "error" /\ UNCHANGED snapshot
    /\ phase = "writing" /\ latest \in outstanding' =>
        phase' \in {"writing", "destroyed"}
    /\ snapshot' # 0 /\ snapshot' # snapshot => phase' = "ready" /\ latest \in outstanding \ aborted
    /\ phase = "destroyed" => UNCHANGED <<latest, phase, snapshot, aborted>>
Safety == [][SafeStep]_vars
=========================================================================
