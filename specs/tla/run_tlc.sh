#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
OUT_DIR="$ROOT_DIR/reports/tla"
TLA_JAR="${TLA_JAR:-${TLA2TOOLS_JAR:-$HOME/.local/share/tla/tla2tools.jar}}"

mkdir -p "$OUT_DIR"
rm -f "$SCRIPT_DIR"/*_TTrace_*.tla "$SCRIPT_DIR"/*_TTrace_*.bin

SPECS=(
    Interner
    WasmHeap
    AccountForm
    AccountEdits
    AccountViewport
    AppKitClose
    AndroidAccount
    AndroidIme
    BenchSeries
    LabStartup
    ReportFinder
    DocsSearch
    ReportShare
    PreviewViewer
    CatalogStartup
    CatalogSource
    FieldViews
    DashboardOrder
    WideRedraw
    DashboardLifecycle
    ExplicitMount
    ViewerPairs
    ViewerWait
    KitModuleCache
    ThemeSync
    KitDrawer
    Showcase
    TableSeek
    TableCells
    SeekBatch
    WaylandInput
    Win32Text
    FontFallback
    AgentControls
    ModalFocus
    FocusRing
    TabKeys
    AccordionKeys
    AccordionBatch
    DialogKeys
    AgentRefresh
    AccountView
    AccountVisibility
    AccountEdit
    AccountCancellation
    ProjectBrowser
    ProjectPages
    ProjectJump
    TeamDirectory
    DirectoryFilter
    TaskBoard
    TaskPages
    TaskPosition
    TaskTitle
    PeriodCursor
    TaskKeys
    FormReset
    FormErrors
    Combobox
    AppShell
    Settings
    Invitations
    InvitationLabels
    InvitationEdits
    InvitationRetry
    InvitationPrefix
    Inbox
    InboxCursor
    InboxRequest
    PointerIdle
    DashboardMirror
    DashboardPairs
    FlatTile
    TileStores
    GenerationalHandle
    IdMapTruncate
    IdMapRemoveRange
    NativeAgentAppend
    EventLoopScheduler
    FrameSyncGpuLifecycle
    ReactiveDependencyGraph
    SpscMpscQueue
    WindowResourceLifecycle
    GsapBridgeLifecycle
    RoundedSpan
    UniformRows
    UniformMaterialize
    NativePlatformLifecycle
    WebRevision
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
