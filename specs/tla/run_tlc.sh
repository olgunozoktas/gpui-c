#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
OUT_DIR="$ROOT_DIR/reports/tla"
TLA_JAR="${TLA_JAR:-/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/9235329e-94ef-48cd-ab37-ea867c27b315/scratch/tools/tla2tools.jar}"

mkdir -p "$OUT_DIR"
rm -f "$SCRIPT_DIR"/*_TTrace_*.tla "$SCRIPT_DIR"/*_TTrace_*.bin

SPECS=(
    GenerationalHandle
    EventLoopScheduler
    FrameSyncGpuLifecycle
    ReactiveDependencyGraph
    SpscMpscQueue
    WindowResourceLifecycle
    GsapBridgeLifecycle
    NativePlatformLifecycle
)

FAIL=0
for spec in "${SPECS[@]}"; do
    echo "=== Running TLC on $spec ==="
    if java -XX:+UseParallelGC -cp "$TLA_JAR" tlc2.TLC \
        -workers auto \
        -cleanup \
        -metadir "/tmp/tlc_${spec}" \
        -config "$SCRIPT_DIR/${spec}.cfg" \
        "$SCRIPT_DIR/${spec}.tla" > "$OUT_DIR/${spec}.log" 2>&1; then
        grep -E 'Model checking completed|states generated' "$OUT_DIR/${spec}.log" | tail -n 2
    else
        echo "FAILED: $spec"
        tail -n 30 "$OUT_DIR/${spec}.log"
        FAIL=1
    fi
done

exit $FAIL
