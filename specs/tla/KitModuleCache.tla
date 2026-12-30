------------------------- MODULE KitModuleCache -------------------------
\* Two possible source contents per module. Each build reads one immutable
\* snapshot. A cache may retain a response from any earlier build.
Modules == {"agent", "shell", "account"}
Builds == [Modules -> BOOLEAN]
VARIABLES cached, current

Init ==
    /\ cached \in Builds
    /\ current = cached

\* Include unchanged builds, simultaneous edits and reversions.
Next ==
    /\ cached' = current
    /\ current' \in Builds

\* Represent a versioned URL by the module name and its final contents.
\* Assume distinct final contents have distinct versions and the cache
\* matches the full URL. Imports are resolved before versioning the parent.
URLs(b) ==
    LET agentURL == [name |-> "agent", source |-> b.agent]
        shellURL == [name |-> "shell", source |-> b.shell, agent |-> agentURL]
        accountURL == [name |-> "account", source |-> b.account,
                       shell |-> shellURL, agent |-> agentURL]
    IN [agent |-> agentURL, shell |-> shellURL, account |-> accountURL]

Closure == [agent |-> {"agent"}, shell |-> {"shell", "agent"}, account |-> Modules]

ExactReuse ==
    \A m \in Modules :
        (URLs(cached)[m] = URLs(current)[m]) <=>
        (\A d \in Closure[m] : cached[d] = current[d])

SharedImports ==
    LET urls == URLs(current)
    IN /\ urls.account.shell = urls.shell
       /\ urls.account.agent = urls.agent
       /\ urls.account.shell.agent = urls.agent
=========================================================================
