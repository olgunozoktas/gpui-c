# Agent ID

An Apache-2.0 C99 index for portable UI automation. Copy [id_map.h](id_map.h) for C99 or C++11. Add [agent_ui.h](agent_ui.h) for optional C99 host callbacks. No runtime dependencies beyond the standard library.

```c
gpui_id_map_t ids = {0};
uint64_t key = gpui_map_key(7, 104);
int row = gpui_id_map_insert(&ids, key);
if (row >= 0) {
    /* Store your control at row. gpui_id_map_find(&ids, key) returns row. */
}
gpui_id_map_destroy(&ids);
```

Choose stable domain and local numbers. Send 64-bit keys as decimal strings through JSON. All key bits are usable. Reserve before bulk insert. Growth preserves row numbers. Reset clears the index and retains storage. Destroy releases storage. Never copy ownership or mutate concurrently. Duplicate keys and errors return negative results. A failed allocation leaves existing rows usable.

The map stores dense keys and one-based positions in a power-of-two linear probing table. Load stays at or below two thirds. Maximum capacity is 2³⁰ entries subject to address space and available memory. Expect constant average lookup with well-distributed application keys. Clustered IDs can cause linear search. Avoid untrusted key selection. Reset clears the allocated slot array.

## Actions

See [test_ui.c](test_ui.c) for a complete callback host. Use aid_inspect to read public state, logical bounds and packed foreground/background colors supplied by the host. Use aid_perform with the observed revision and a single allowed operation. Supported requests cover press, focus, toggle, numeric value, write-only text, select, scroll, drag, expand and collapse. The host implements effects, checks permissions and domain limits and advances its revision on every relevant change. Callbacks run on the UI thread. Never use an ID as authorization. Mark private fields and keep secrets out of public labels. A null apply callback enables inspection only.

## Reproduce

```sh
sh check.sh
CFLAGS="-fsanitize=address,undefined" sh check.sh
gcc -std=c99 -O3 -march=native -DNDEBUG bench.c -o bench
taskset -c 2 ./bench
```

One Linux AMD EPYC 9V74 thread, GCC 14. Median of three builds and seven lookup batches. Each batch uses 262,144 precomputed queries with 25% misses. Both algorithms return insertion positions and check results. [Raw results](results.json).

| IDs | Map build ms | Map ns/query | Binary search ns/query | Ratio | Map array bytes |
|---:|---:|---:|---:|---:|---:|
| 512 | 0.003 | 12.94 | 56.89 | 4.39× | 8,192 |
| 1M | 38.64 | 49.52 | 465.87 | 9.41× | 16,388,608 |
| 5M | 491.34 | 139.29 | 1,414.30 | 10.15× | 73,554,432 |
| 10M | 919.41 | 104.23 | 1,201.75 | 11.53× | 147,108,864 |

The binary search baseline sorts pairs with qsort. The map pre-reserves its capacity. Retained bytes exclude allocator overhead, temporary buffers and host records. The 5M run was slower per query than 10M. Repeat on target hardware before estimating latency. No rendering, IPC, callbacks or assistive technology are timed. See [handoff](docs/HANDOFF.md).
