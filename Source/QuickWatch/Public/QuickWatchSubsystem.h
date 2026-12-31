// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "QuickWatchTypes.h"
#include "QuickWatchSubsystem.generated.h"

class AActor;
class SQuickWatchOverlay;
class FQuickWatchInputProcessor;

DECLARE_DYNAMIC_DELEGATE(FQuickWatchActionDelegate);

UCLASS()
class QUICKWATCH_API UQuickWatchSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual ~UQuickWatchSubsystem() override;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// ========================================================================
	// Blueprint API - Top-Left HUD & Menu (Preserved 100% from v1.0)
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void WatchProperty(UObject* WorldContextObject, UObject* Target, FName PropertyName, FString Label = TEXT(""), FString Category = TEXT("General"));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void UnwatchProperty(UObject* WorldContextObject, UObject* Target, FName PropertyName);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void WatchAllProperties(UObject* WorldContextObject, UObject* Target);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void WatchValue(UObject* WorldContextObject, FName Key, const FString& Value, FLinearColor Color = FLinearColor(1.f, 1.f, 1.f, 1.f), FString Category = TEXT("Values"));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void RegisterBlueprintAction(UObject* WorldContextObject, UObject* Owner, FName ActionName, FString Category, FQuickWatchActionDelegate OnExecute);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void ClearWatches(UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void SetOverlayVisible(UObject* WorldContextObject, bool bInVisible);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void ToggleDebugMenu(UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static bool LoadPresetByName(UObject* WorldContextObject, const FString& PresetName);

	// ========================================================================
	// Blueprint API - Floating World-Space Actor Callouts (Preserved from v1.0)
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void WatchActorCallout(UObject* WorldContextObject, AActor* TargetActor, FName PropertyPath, FString Label = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void WatchClassCallout(UObject* WorldContextObject, UClass* TargetClass, FName PropertyPath, FString Label = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void SetActorCalloutValue(UObject* WorldContextObject, AActor* TargetActor, FName Key, const FString& Value);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void ReportActorProblem(UObject* WorldContextObject, AActor* TargetActor, FName Key, const FString& Message);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void ClearActorProblem(UObject* WorldContextObject, AActor* TargetActor, FName Key);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Callouts", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void SetWorldCalloutsEnabled(UObject* WorldContextObject, bool bEnabled);

	// ========================================================================
	// Blueprint API - v2.0 Instrumentation, Timeline & Session Recording
	// ========================================================================

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Tracing", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void RecordDeveloperEvent(UObject* WorldContextObject, const FString& Category, const FString& Message);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Tracing", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void RecordFunctionExecution(UObject* TargetObject, const FString& FunctionName, float DurationMs, const FString& InputsSummary = TEXT(""), const FString& ReturnSummary = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Tracing", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void RecordRpcEvent(UObject* TargetObject, const FString& RpcName, const FString& Direction, const FString& ParamsSummary = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Session", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void AddTimelineBookmark(UObject* WorldContextObject, const FString& Label);

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Session", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void StartSessionRecording(UObject* WorldContextObject, const FString& SessionName = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "QuickWatch|Session", meta = (WorldContext = "WorldContextObject", DevelopmentOnly))
	static void StopSessionRecording(UObject* WorldContextObject);

	// ========================================================================
	// Experienced C++ Power API
	// ========================================================================

	void RegisterCustomGetter(UObject* Owner, FName Key, const FString& Label, const FString& Category, TFunction<FString()> Getter);
	void UnregisterCustomGetter(FName Key);

	void RegisterCustomAction(UObject* Owner, FName Key, const FString& Label, const FString& Category, TFunction<void()> Callback);
	void UnregisterCustomAction(FName Key);

	static UQuickWatchSubsystem* Get(UObject* WorldContextObject);

	// ========================================================================
	// Internal API - HUD, Menu, World Callouts, Presets (v1.0 + v2.0)
	// ========================================================================

	void AddPropertyWatchInternal(UObject* Target, FName PropertyName, const FString& Label, const FString& Category = TEXT("General"), const FString& OverlayGroup = TEXT("Default"));
	void RemovePropertyWatchInternal(UObject* Target, FName PropertyName);
	void RemoveManualValueInternal(FName Key);
	bool IsPropertyWatched(UObject* Target, FName PropertyName) const;
	void AddAllPropertiesInternal(UObject* Target);
	void SetManualValueInternal(FName Key, const FString& Value, FLinearColor Color, const FString& Category = TEXT("Values"));
	void ClearAllInternal();
	void PruneDestroyedWatches();

	// Graphing toggle per watched property
	void SetPropertyGraphEnabled(UObject* Target, FName PropertyName, bool bEnabled);
	void ResetPropertyGraph(UObject* Target, FName PropertyName);
	void SetPropertyGraphPaused(UObject* Target, FName PropertyName, bool bPaused);

	// World Callout Internals
	void AddActorCalloutInternal(AActor* TargetActor, FName PropertyPath, const FString& Label);
	void RemoveActorCalloutInternal(AActor* TargetActor, FName PropertyPath);
	bool IsActorCalloutWatched(AActor* TargetActor, FName PropertyPath) const;

	void AddClassCalloutInternal(UClass* TargetClass, FName PropertyPath, const FString& Label);
	void RemoveClassCalloutInternal(UClass* TargetClass, FName PropertyPath);
	bool IsClassCalloutWatched(UClass* TargetClass, FName PropertyPath) const;

	void SetActorCalloutValueInternal(AActor* TargetActor, FName Key, const FString& Value);
	void ReportActorProblemInternal(AActor* TargetActor, FName Key, const FString& Message);
	void ClearActorProblemInternal(AActor* TargetActor, FName Key);
	void ClearWorldCalloutsInternal();

	void ToggleWorldCalloutsInternal() { bWorldCalloutsEnabled = !bWorldCalloutsEnabled; }
	void ToggleCalloutQuietModeInternal() { bCalloutQuietMode = !bCalloutQuietMode; }
	void CycleFocusedCalloutActorInternal();
	void SetFocusedCalloutActorInternal(AActor* Actor);

	bool AreWorldCalloutsEnabled() const { return bWorldCalloutsEnabled; }
	bool IsCalloutQuietMode() const { return bCalloutQuietMode; }
	bool HasActiveCallouts() const { return CachedCalloutActors.Num() > 0; }
	AActor* GetFocusedCalloutActor() const { return FocusedCalloutActor.Get(); }

	const TArray<TWeakObjectPtr<AActor>>& GetCachedCalloutActors() const { return CachedCalloutActors; }
	const TArray<FQuickWatchActorCalloutRule>& GetActorCalloutRules() const { return ActorCalloutRules; }
	const TArray<FQuickWatchClassCalloutRule>& GetClassCalloutRules() const { return ClassCalloutRules; }
	const TMap<FObjectKey, TMap<FName, FQuickWatchActorValue>>& GetActorCalloutValues() const { return ActorCalloutValues; }
	const TMap<FObjectKey, TMap<FName, FQuickWatchActorProblem>>& GetActorCalloutProblems() const { return ActorCalloutProblems; }
	TMap<FObjectKey, TMap<FName, FQuickWatchCalloutRuntimeState>>& GetCalloutRuntimeStates() { return CalloutRuntimeStates; }

	void ToggleVisibleInternal() { bVisible = !bVisible; Settings.OverlayConfig.bOverlayEnabled = bVisible; }
	void ToggleFrozenInternal() { bFrozen = !bFrozen; }
	void ToggleStatsInternal() { bShowStats = !bShowStats; }
	void ResetAllStatsInternal();
	void SetMenuOpenInternal(bool bOpen);
	void ToggleMenuInternal() { SetMenuOpenInternal(!bMenuOpen); }

	bool SaveCurrentPreset(const FString& PresetName);
	bool LoadPreset(const FString& PresetName);
	bool DeletePreset(const FString& PresetName);
	void SetAutoLoadPreset(const FString& PresetName);
	const FQuickWatchPresetStore& GetPresetStore() const { return PresetStore; }
	FString BuildSnapshotText() const;

	// ========================================================================
	// v2.0 Debugging Suite APIs (Timeline, Watchpoints, Functions, Snapshots, Sessions, Settings, Telemetry)
	// ========================================================================

	// Centralized Game-Thread Sampling Tick (can also be stepped deterministically in tests)
	void StepSampling(double CurrentTimeSeconds);

	// Timeline
	void PushTimelineEvent(FQuickWatchTimelineEvent&& Event);
	void AddBookmarkInternal(const FString& Label);
	void ClearTimeline();
	void SetTimelinePaused(bool bPaused) { bTimelinePaused = bPaused; }
	bool IsTimelinePaused() const { return bTimelinePaused; }
	const TArray<FQuickWatchTimelineEvent>& GetTimelineEvents() const { return TimelineEvents; }

	// Conditional Watchpoints
	uint32 AddWatchpointRule(FQuickWatchWatchpointRule&& Rule);
	bool RemoveWatchpointRule(uint32 RuleId);
	void SetWatchpointEnabled(uint32 RuleId, bool bEnabled);
	void ClearWatchpoints();
	const TArray<FQuickWatchWatchpointRule>& GetWatchpointRules() const { return WatchpointRules; }
	TArray<FQuickWatchWatchpointRule>& GetWatchpointRulesMutable() { return WatchpointRules; }

	// Selective Function Monitor
	void EnableFunctionMonitor(const FString& ClassName, const FString& FunctionName, UObject* OptionalTargetFilter = nullptr, double SlowThresholdMs = -1.0);
	void DisableFunctionMonitor(const FString& ClassName, const FString& FunctionName);
	bool IsFunctionMonitored(const FString& ClassName, const FString& FunctionName) const;
	void RecordFunctionCallInternal(
		UObject* TargetObject,
		const FString& ClassName,
		const FString& FunctionName,
		double DurationMs,
		const FString& InputsSummary = FString(),
		const FString& OutputsSummary = FString(),
		const FString& ReturnSummary = FString()
	);
	void ClearFunctionHistory();
	const TMap<FName, FQuickWatchFunctionMonitorEntry>& GetFunctionMonitors() const { return FunctionMonitors; }
	const TArray<FQuickWatchFunctionCallRecord>& GetFunctionCallHistory() const { return FunctionCallHistory; }

	// Instrumented RPC Log
	void RecordRpcEventInternal(UObject* TargetObject, const FString& RpcName, const FString& Direction, const FString& ParamsSummary);
	void ClearRpcHistory() { RpcHistory.Reset(); }
	const TArray<FQuickWatchRpcRecord>& GetRpcHistory() const { return RpcHistory; }

	// Snapshots
	uint32 CaptureAndStoreSnapshot(UObject* Target, const FString& SnapshotName = TEXT(""), bool bIncludeEngineProps = false);
	const FQuickWatchObjectSnapshot* FindSnapshot(uint32 SnapshotId) const;
	void RemoveSnapshot(uint32 SnapshotId);
	void ClearSnapshots() { StoredSnapshots.Reset(); }
	const TArray<FQuickWatchObjectSnapshot>& GetStoredSnapshots() const { return StoredSnapshots; }

	// Session Recording
	void StartRecordingInternal(const FString& SessionName = TEXT(""));
	void StopRecordingInternal();
	void PauseRecordingInternal(bool bPause);
	bool IsRecording() const { return bIsRecording; }
	bool IsRecordingPaused() const { return bRecordingPaused; }
	FQuickWatchSessionData BuildCurrentSessionData() const;
	bool ExportCurrentSessionToFile(const FString& FilePath) const;
	bool ExportCurrentReportToFile(const FString& FilePath) const;

	// Settings & Overlay Configuration
	const FQuickWatchSettings& GetSettings() const { return Settings; }
	FQuickWatchSettings& GetSettingsMutable() { return Settings; }
	void ApplySettings(const FQuickWatchSettings& NewSettings, bool bSaveToDisk = true);
	void ResetSettingsToDefaults(bool bSaveToDisk = true);

	// Customizable Hotkeys & Live Key Capture
	void BeginKeyBindCapture(EQuickWatchKeyBindTarget Target) { PendingKeyBindTarget = Target; }
	void CancelKeyBindCapture() { PendingKeyBindTarget = EQuickWatchKeyBindTarget::None; }
	EQuickWatchKeyBindTarget GetPendingKeyBindTarget() const { return PendingKeyBindTarget; }
	void SetKeyBindChord(EQuickWatchKeyBindTarget Target, const FQuickWatchKeyChord& Chord, bool bSaveToDisk = true);

	// Shared Debug Suite Widget (embedded in Editor SDockTab or standalone SWindow)
	TSharedPtr<class SWidget> GetOrCreateDebugSuiteContent();
	TSharedPtr<class SWidget> GetOverlayLifetimeHandle() const;
	void NotifyEditorTabVisibilityChanged(bool bIsOpen);
	bool IsDeinitializing() const { return bIsDeinitializing; }

	// Interactive Aim Picker (Live Cursor / Crosshair Trace + 3D Highlight + HUD Card)
	void SetAimPickActive(bool bActive);
	bool IsAimPickActive() const { return bAimPickActive; }
	void ConfirmAimPick();
	void CancelAimPick();
	void UpdateAimPickTrace();
	AActor* GetAimPickHoveredActor() const { return AimPickHoveredActor.Get(); }
	bool HasAimPickHit() const { return bAimPickHasHit; }
	const FString& GetAimPickHoveredComponentName() const { return AimPickHoveredComponentName; }
	float GetAimPickHitDistance() const { return AimPickHitDistance; }
	FVector2D GetAimPickScreenPos() const { return AimPickScreenPos; }
	double GetAimPickActivatedTime() const { return AimPickActivatedTime; }

	// Self-Performance Telemetry
	const FQuickWatchPerfStats& GetPerfStats() const { return PerfStats; }
	void UpdatePerfMemoryEstimate();

	// Basic Accessors
	bool IsOverlayVisible() const { return bVisible && Settings.OverlayConfig.bOverlayEnabled; }
	bool IsMenuOpen() const { return bMenuOpen; }
	bool IsFrozen() const { return bFrozen; }
	bool IsShowingStats() const { return bShowStats; }
	double GetSampleInterval() const { return SampleIntervalSeconds; }
	int32 GetNumericPrecision() const { return FMath::Clamp(Settings.NumericPrecision, 0, 6); }
	uint32 GetWatchRevision() const { return WatchRevision; }
	uint32 GetActionRevision() const { return ActionRevision; }

	const TArray<FWatchedPropertyEntry>& GetWatchedProperties() const { return WatchedProperties; }
	TArray<FWatchedPropertyEntry>& GetWatchedPropertiesMutable() { return WatchedProperties; }
	const TArray<FWatchedCustomGetterEntry>& GetCustomGetters() const { return CustomGetters; }
	const TMap<FName, FWatchedManualEntry>& GetManualValues() const { return ManualValues; }
	const TArray<FQuickWatchActionEntry>& GetRegisteredActions() const { return RegisteredActions; }

	// Throttled cleanup (runs at most once per second)
	void PruneInvalidEntriesIfNeeded(double CurrentTime);

private:
	bool HandleCoreTicker(float DeltaTime);
	void EvaluateWatchpoints(double CurrentTime);
	bool EvaluateClause(const FQuickWatchConditionClause& Clause, FString& OutObservedText) const;
	void EnsureOverlayCreated();
	void TryAutoLoadPreset();
	void RegisterActorSpawnedHandler();
	void OnActorSpawned(AActor* SpawnedActor);
	void TrackCalloutActor(AActor* Actor);
	void RebuildCalloutActorCache();
	void TrackObservedObject(const UObject* Obj);

	TArray<FWatchedPropertyEntry> WatchedProperties;
	TArray<FWatchedCustomGetterEntry> CustomGetters;
	TMap<FName, FWatchedManualEntry> ManualValues;
	TArray<FQuickWatchActionEntry> RegisteredActions;
	FQuickWatchPresetStore PresetStore;

	// v2.0 Debugging State
	FQuickWatchSettings Settings;
	FQuickWatchPerfStats PerfStats;
	TArray<FQuickWatchTimelineEvent> TimelineEvents;
	TArray<FQuickWatchWatchpointRule> WatchpointRules;
	TMap<FName, FQuickWatchFunctionMonitorEntry> FunctionMonitors;
	TArray<FQuickWatchFunctionCallRecord> FunctionCallHistory;
	TArray<FQuickWatchRpcRecord> RpcHistory;
	TArray<FQuickWatchObjectSnapshot> StoredSnapshots;
	TMap<uint32, FQuickWatchObjectDescriptor> ObservedObjectsMap;

	// World-Space Callout Storage & Zero-Scan Actor Cache
	TArray<FQuickWatchActorCalloutRule> ActorCalloutRules;
	TArray<FQuickWatchClassCalloutRule> ClassCalloutRules;
	TMap<FObjectKey, TMap<FName, FQuickWatchActorValue>> ActorCalloutValues;
	TMap<FObjectKey, TMap<FName, FQuickWatchActorProblem>> ActorCalloutProblems;
	TMap<FObjectKey, TMap<FName, FQuickWatchCalloutRuntimeState>> CalloutRuntimeStates;
	TArray<TWeakObjectPtr<AActor>> CachedCalloutActors;
	TWeakObjectPtr<AActor> FocusedCalloutActor;
	FDelegateHandle ActorSpawnedHandle;
	FTSTicker::FDelegateHandle TickerHandle;

	TSharedPtr<SQuickWatchOverlay> OverlayWidget;
	TSharedPtr<FQuickWatchInputProcessor> InputProcessor;
	FTimerHandle AutoLoadTimerHandle;
	int32 AutoLoadAttempts = 0;

	// Session state
	bool bIsRecording = false;
	bool bRecordingPaused = false;
	bool bTimelinePaused = false;
	FString CurrentSessionId;
	FString CurrentSessionName;
	FString SessionStartIso;
	double SessionStartTimeSeconds = 0.0;
	double AccumulatedRecordingSeconds = 0.0;
	double LastRecordingTickTime = 0.0;

	uint64 NextEventId = 1;
	uint64 NextFunctionRecordId = 1;
	uint64 NextRpcRecordId = 1;
	uint32 NextWatchpointId = 1;
	uint32 NextSnapshotId = 1;

	double SampleIntervalSeconds = 1.0 / 15.0; // ~15 Hz reflection sampling
	double NextPruneTime = 0.0;
	uint32 WatchRevision = 0;
	uint32 ActionRevision = 0;
	bool bVisible = true;
	bool bMenuOpen = false;
	bool bFrozen = false;
	bool bShowStats = false;
	bool bWorldCalloutsEnabled = true;
	bool bCalloutQuietMode = true;
	bool bPrevShowMouseCursor = false;
	bool bIsDeinitializing = false;
	EQuickWatchKeyBindTarget PendingKeyBindTarget = EQuickWatchKeyBindTarget::None;

	// Interactive Aim Picker state
	bool bAimPickActive = false;
	bool bAimPickHasHit = false;
	TWeakObjectPtr<AActor> AimPickHoveredActor;
	FString AimPickHoveredComponentName;
	FVector AimPickHitLocation = FVector::ZeroVector;
	FVector AimPickHitNormal = FVector::UpVector;
	float AimPickHitDistance = 0.0f;
	FVector2D AimPickScreenPos = FVector2D::ZeroVector;
	double AimPickActivatedTime = 0.0;
};

// ============================================================================
// C++ Power Macros (zero overhead - completely stripped in Shipping builds)
// ============================================================================

#if !UE_BUILD_SHIPPING

	#define QUICK_WATCH_PROP(TargetObj, PropName) \
		UQuickWatchSubsystem::WatchProperty(TargetObj, TargetObj, FName(#PropName))

	#define QUICK_WATCH_PATH(TargetObj, PathStr, LabelStr, CategoryStr) \
		UQuickWatchSubsystem::WatchProperty(TargetObj, TargetObj, FName(TEXT(PathStr)), TEXT(LabelStr), TEXT(CategoryStr))

	#define QUICK_WATCH_GETTER(OwnerObj, CategoryStr, LabelStr, LambdaExpr) \
		do { \
			if (UQuickWatchSubsystem* _QWSub = UQuickWatchSubsystem::Get(OwnerObj)) { \
				auto _QWLambda = LambdaExpr; \
				_QWSub->RegisterCustomGetter(OwnerObj, FName(TEXT(LabelStr)), TEXT(LabelStr), TEXT(CategoryStr), \
					[_QWLambda]() mutable -> FString { return QuickWatchDetail::ToDebugString(_QWLambda()); }); \
			} \
		} while (0)

	#define QUICK_WATCH_ACTION(OwnerObj, CategoryStr, LabelStr, LambdaExpr) \
		do { \
			if (UQuickWatchSubsystem* _QWSub = UQuickWatchSubsystem::Get(OwnerObj)) { \
				_QWSub->RegisterCustomAction(OwnerObj, FName(TEXT(LabelStr)), TEXT(LabelStr), TEXT(CategoryStr), LambdaExpr); \
			} \
		} while (0)

	#define QUICK_WATCH_VAL(WorldCtx, KeyStr, Fmt, ...) \
		UQuickWatchSubsystem::WatchValue(WorldCtx, FName(TEXT(KeyStr)), FString::Printf(TEXT(Fmt), ##__VA_ARGS__))

	#define QUICK_CALLOUT_PROP(ActorObj, PropName) \
		UQuickWatchSubsystem::WatchActorCallout(ActorObj, ActorObj, FName(#PropName))

	#define QUICK_CALLOUT_CLASS(WorldCtx, ActorClassPtr, PathStr) \
		UQuickWatchSubsystem::WatchClassCallout(WorldCtx, ActorClassPtr, FName(TEXT(PathStr)))

	#define QUICK_CALLOUT_VAL(ActorObj, KeyStr, Fmt, ...) \
		UQuickWatchSubsystem::SetActorCalloutValue(ActorObj, ActorObj, FName(TEXT(KeyStr)), FString::Printf(TEXT(Fmt), ##__VA_ARGS__))

	#define QUICK_CALLOUT_PROBLEM(ActorObj, KeyStr, MsgStr) \
		UQuickWatchSubsystem::ReportActorProblem(ActorObj, ActorObj, FName(TEXT(KeyStr)), TEXT(MsgStr))

	#define QUICK_CALLOUT_CLEAR_PROBLEM(ActorObj, KeyStr) \
		UQuickWatchSubsystem::ClearActorProblem(ActorObj, ActorObj, FName(TEXT(KeyStr)))

#else
	#define QUICK_WATCH_PROP(TargetObj, PropName) ((void)0)
	#define QUICK_WATCH_PATH(TargetObj, PathStr, LabelStr, CategoryStr) ((void)0)
	#define QUICK_WATCH_GETTER(OwnerObj, CategoryStr, LabelStr, LambdaExpr) ((void)0)
	#define QUICK_WATCH_ACTION(OwnerObj, CategoryStr, LabelStr, LambdaExpr) ((void)0)
	#define QUICK_WATCH_VAL(WorldCtx, KeyStr, Fmt, ...) ((void)0)
	#define QUICK_CALLOUT_PROP(ActorObj, PropName) ((void)0)
	#define QUICK_CALLOUT_CLASS(WorldCtx, ActorClassPtr, PathStr) ((void)0)
	#define QUICK_CALLOUT_VAL(ActorObj, KeyStr, Fmt, ...) ((void)0)
	#define QUICK_CALLOUT_PROBLEM(ActorObj, KeyStr, MsgStr) ((void)0)
	#define QUICK_CALLOUT_CLEAR_PROBLEM(ActorObj, KeyStr) ((void)0)
#endif
