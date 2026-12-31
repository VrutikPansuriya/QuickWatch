# QuickWatch v2.0 Technical Architecture

## Module Separation

QuickWatch is split into two cleanly separated Unreal Engine modules with zero third-party or game-project dependencies:

| Module | Type | Responsibility |
|---|---|---|
| **`QuickWatch`** | `Runtime` | Core `UQuickWatchSubsystem`, typed reflection (`QuickWatchReflection`), selective instrumentation (`QuickWatchInstrumentation`), multi-PIE network inspector (`QuickWatchNetwork`), session JSON & Markdown reporting (`QuickWatchSession`), preset/settings persistence (`QuickWatchPresets`), unified 9-tab in-game Slate Debug Suite (`SQuickWatchOverlay`, `SQuickWatchGraphWidget`), and floating 3D Callouts (`SQuickWatchWorldCallouts`). |
| **`QuickWatchTests`** | `Editor` | Unreal Automation Test suite (`QuickWatch.*`) verifying reflection, containers, null/destroyed object safety, comparison, function introspection, JSON round-trip, and scaling performance. |

## Threading & Memory Safety

- **Game-Thread Ownership**: All `UObject` inspection, `FProperty` access, `TActorIterator` scans, and `ProcessEvent` invocations execute strictly on the Game Thread via `FTSTicker::GetCoreTicker()`.
- **GC-Safe References**: Every stored `UObject` / `AActor` / `UClass` / `UFunction` reference uses `TWeakObjectPtr` or `FObjectKey`. Raw pointers are never retained across frames or serialized.
- **Immutable Serializable Descriptors**: Session recordings and snapshots store `FQuickWatchObjectDescriptor` (session-local `UniqueID`, name, class, outer, path, net role) rather than live pointers.
- **Bounded Ring Buffers**: `TimelineEvents`, `FunctionCallHistory`, `RpcHistory`, and `FQuickWatchNumericSeries::Samples` enforce configurable upper bounds, tracking dropped counts in `FQuickWatchPerfStats`.

## Execution Flow

1. **Discovery**: `QuickWatchNetwork::EnumerateGameWorlds` enumerates active PIE/Standalone worlds from `GEngine->GetWorldContexts()`.
2. **Sampling Loop**: `UQuickWatchSubsystem::StepSampling` runs at the configured `SamplingHz` (skipped immediately when no watches, getters, or watchpoints are active) and measures its own execution time into `PerfStats`.
3. **Typed Change Detection**: `QuickWatchReflection::ReadTypedValueBySegments` reads directly into `FQuickWatchTypedValue` and compares via `EqualsTyped()` before formatting strings, avoiding per-frame string allocations when values are unchanged.
4. **Watchpoints & Timeline**: State changes and triggered watchpoints emit `[SAMPLED]` events; `QUICK_WATCH_FUNC*`, `QUICK_WATCH_RPC`, `QUICK_WATCH_EVENT`, and Bookmarks emit `[INSTRUMENTED]` events into the unified timeline.
5. **Export**: `QuickWatchSession` serializes `FQuickWatchSessionData` to Schema v2.0 JSON or Markdown reports in `Saved/QuickWatch/Sessions/`.
