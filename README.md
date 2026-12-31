# QuickWatch

Zero-dependency Unreal Engine 5 C++ & Slate runtime debugging and inspection suite — live variable inspection, 3D Aim Picker, Corner Watch HUD, opt-in function profiling, and multi-PIE replication diffing.

**Creator:** Vrutik Pansuriya (`VPGameTech`) · **Status:** Submitted to Fab — Awaiting Approval

## Core Capabilities

1. **Object Explorer (`Inspect` tab)** — Discover runtime Actors, Components, and nested `UObject`s; Aim Pick or search actors in level; drill into nested structs, arrays, sets, maps, and object references; inline-edit values; capture snapshots and assign Compare A/B targets.
2. **Variable Watcher & Real-Time Graphs (`Watch` tab)** — Type-safe change detection (`FQuickWatchTypedValue`) across primitives, math types (`FVector`, `FVector2D`, `FVector3f`, `FRotator`, `FQuat`, `FTransform`, `FLinearColor`, `FColor`), containers (`TArray`, `TSet`, `TMap`), enums, and object/soft-object references, paired with embedded Slate time-series graphs (Current, Min, Max, Avg, 10s/30s/60s window, CSV export) and Conditional Watchpoints.
3. **Function Browser & Opt-In Function Monitor (`Functions` tab)** — Execute registered Quick Actions and zero-param callable functions, browse reflected `UFunction`s with flags and signatures, and selectively profile C++ and Blueprint functions via opt-in instrumentation (`QUICK_WATCH_FUNC` / `RecordFunctionExecution`) with invocation counts, avg/max/last ms, and slow-call history.
4. **Unified Historical State Timeline (`Timeline` tab)** — Chronological event log distinguishing `[SAMPLED]` observations from `[INSTRUMENTED]` synchronous events, with search, pause/resume, and bookmarks.
5. **Conditional Watchpoints (`Watch` tab)** — Rule-based alerts (`<`, `<=`, `>`, `>=`, `==`, `!=`, `Contains`, AND/OR clauses) with edge-triggering and cooldowns to prevent per-frame alert spam.
6. **Object State Comparison (`Compare` tab)** — Compare two live runtime objects or two historical snapshots side-by-side with `All` / `Different` / `Identical` / `Missing` filters.
7. **Multiplayer Debug Inspector (`Network` tab)** — Multi-PIE world discovery (Listen/Dedicated Server + Clients), NetRole, Authority, LocalControl, Owner/NetConnection, replicated property mismatch detection (`SYNCED` / `MISMATCH`), and instrumented RPC logging.
8. **Runtime Debug Overlay & 3D World Callouts** — Unified 9-tab Slate Debug Suite (`F7`), lightweight Corner Watch HUD (`F8`), and distance/screen-culled floating 3D actor callouts (`F6`) with Quiet Mode and red problem badges.
9. **Session Recording & Debug Reports (`Sessions` tab)** — Start/Stop recording, export structured JSON, generate readable Markdown debug reports, and compare saved sessions.
10. **Self-Performance Telemetry & Shipping Strip (`Settings` tab)** — Live capture overhead (ms), estimated memory usage (KB), captured/dropped events, persistent settings (`Config/QuickWatch/Settings.json`), and cleanly compiled out in Shipping builds.

## Installation

### Blueprint-Only or C++ Projects (Prebuilt Win64 — Plug & Play)
1. Download the prebuilt Win64 ZIP matching your Unreal Engine version from the **Downloads** section below.
2. Extract the `QuickWatch` folder into `YourProject/Plugins/QuickWatch/`.
3. Launch your project and enable **QuickWatch** under **Edit → Plugins → Developer Tools**.

### C++ Projects (Source-Only Package)
1. Download the source-only ZIP for your Unreal Engine version below and extract it into `YourProject/Plugins/QuickWatch/`.
2. Enable `QuickWatch` in your `.uproject` file (or via **Edit → Plugins → Developer Tools**).
3. Regenerate Visual Studio / Rider project files and build the **Development Editor** target.

## Downloads (All Versions)

### Prebuilt Win64 Releases (Ready for `Plugins/` — Blueprint & C++)

| Unreal Engine | Platform | Size | File |
| :--- | :--- | :--- | :--- |
| UE 5.8 | Win64 | 30.09 MB | [QuickWatch-UE5.8-Win64.zip](./Releases/QuickWatch-UE5.8-Win64.zip) |
| UE 5.7 | Win64 | 29.01 MB | [QuickWatch-UE5.7-Win64.zip](./Releases/QuickWatch-UE5.7-Win64.zip) |
| UE 5.6 | Win64 | 29.03 MB | [QuickWatch-UE5.6-Win64.zip](./Releases/QuickWatch-UE5.6-Win64.zip) |
| UE 5.5 | Win64 | 29.05 MB | [QuickWatch-UE5.5-Win64.zip](./Releases/QuickWatch-UE5.5-Win64.zip) |

### Source-Only Packages (C++ Projects)

| Unreal Engine | Package Type | File |
| :--- | :--- | :--- |
| UE 5.8 | Source-only | [QuickWatch_Fab_UE5.8.zip](./QuickWatch_Fab_UE5.8.zip) |
| UE 5.7 | Source-only | [QuickWatch_Fab_UE5.7.zip](./QuickWatch_Fab_UE5.7.zip) |
| UE 5.6 | Source-only | [QuickWatch_Fab_UE5.6.zip](./QuickWatch_Fab_UE5.6.zip) |
| UE 5.5 | Source-only | [QuickWatch_Fab_UE5.5.zip](./QuickWatch_Fab_UE5.5.zip) |
