# Portable library handoff

Read [AGENTS.md](../AGENTS.md) and [the issue template](../.github/ISSUE_TEMPLATE/upgrade.md). Track development in [GPUI-C #1](https://github.com/olgunozoktas/gpui-c/issues/1) and publication in [#2](https://github.com/olgunozoktas/gpui-c/issues/2). This independent history can move without importing GPUI-C.

The original 512-entry fixed index remains useful for embedded callers. The new C99 map separates key lookup from UI storage to avoid copying millions of full widget records. The optional adapter validates requests before host dispatch. See README.md and results.json for tradeoffs, commands and limits. Strict C99, C++11 map tests and C sanitizer runs passed. Start with `sh check.sh`. Keep id_map.h byte-identical to GPUI-C include/gpui/id_map.h. Sync adapter sources under examples/agent-id. Review benchmarks whenever storage changes.

The GitHub integration could not create olgunozoktas/agent-id. After an empty public repository is writable, push this history to main, verify a fresh clone and update downstream links. Until then use the agent-id branch in olgunozoktas/gpui-c. Next test a real platform callback host and memory pressure on target devices.
