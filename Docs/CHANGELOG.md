# QuickWatch Release Notes

## v2.0.0 — Industry-Ready Debugging Suite Upgrade
- **Unified In-Game Debug Suite (`F7`)**: Upgraded the existing `SQuickWatchOverlay` into a flicker-free 9-tab debugging suite (`Inspect`, `Watch`, `Functions`, `Timeline`, `Compare`, `Network`, `Sessions`, `Presets`, `Settings`) while preserving 100% of v1.0 Blueprint APIs, C++ macros, top-left HUD overlay, 3D World Callouts (`F8`/`F6`), and Presets. No separate Editor Nomad Tab is created.
- **Typed Reflection & Change Detection**: Replaced string-only polling with `FQuickWatchTypedValue` supporting primitives, math types (`FVector`, `FVector2D`, `FVector3f`, `FRotator`, `FQuat`, `FTransform`, `FLinearColor`, `FColor`), containers (`TArray`, `TSet`, `TMap`), enums, and object/soft-object references.
- **Real-Time Numeric Graphing**: Added `SQuickWatchGraphWidget` with Current/Min/Max/Avg telemetry and CSV export.
- **Function Browser & Selective Function Monitor**: Added reflected `UFunction` introspection plus zero-global-hook opt-in RAII instrumentation (`QUICK_WATCH_FUNC*`, `RecordFunctionExecution`) and searchable call history.
- **Unified Historical Timeline & Watchpoints**: Added bounded event timeline distinguishing `[SAMPLED]` vs `[INSTRUMENTED]` events, bookmarks, and conditional watchpoints with cooldowns and edge-triggering.
- **Object & Snapshot Comparison**: Added side-by-side live object and snapshot diffing covering properties, containers, components, and object references.
- **Multiplayer Debug Inspector**: Added multi-PIE world discovery, NetRole/Authority/Owner inspection, replicated property mismatch detection, and RPC logging (`QUICK_WATCH_RPC`).
- **Session Recording & Reporting**: Added versioned JSON v2.0 export/import, Markdown debug reports, session comparison, and settings persistence (`Config/QuickWatch/Settings.json`).
- **Automation Tests**: Added `QuickWatch.*` Unreal Automation Test suite.

## v1.0.0 — Initial Release
- Top-left HUD overlay, F7 Debug Menu, floating 3D World Callouts (`F8`/`F6`), dot-path reflection, live inline editing, custom C++ getters/actions, and JSON presets.
