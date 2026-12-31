// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/ObjectKey.h"
#include "Templates/Function.h"
#include <type_traits>

class AActor;

// ============================================================================
// Typed Value Representation (Type-Safe Change Detection & Comparisons)
// ============================================================================

enum class EQuickWatchValueKind : uint8
{
	Invalid = 0,
	Bool,
	Int64,
	Double,
	String,
	Vector,
	Vector2D,
	Rotator,
	Quat,
	Transform,
	LinearColor,
	Enum,
	ObjectRef,
	Container,
	Struct
};

struct QUICKWATCH_API FQuickWatchTypedValue
{
	EQuickWatchValueKind Kind = EQuickWatchValueKind::Invalid;

	bool BoolVal = false;
	int64 IntVal = 0;
	double DoubleVal = 0.0;
	FVector VectorVal = FVector::ZeroVector;
	FVector2D Vector2DVal = FVector2D::ZeroVector;
	FRotator RotatorVal = FRotator::ZeroRotator;
	FQuat QuatVal = FQuat::Identity;
	FTransform TransformVal = FTransform::Identity;
	FLinearColor ColorVal = FLinearColor::White;
	FObjectKey ObjectKeyVal;
	FString StringVal;
	FString TypeName;

	bool IsValidValue() const { return Kind != EQuickWatchValueKind::Invalid; }

	bool IsNumeric() const
	{
		return Kind == EQuickWatchValueKind::Int64 || Kind == EQuickWatchValueKind::Double;
	}

	bool TryGetNumeric(double& OutNumber) const
	{
		if (Kind == EQuickWatchValueKind::Double)
		{
			OutNumber = DoubleVal;
			return true;
		}
		if (Kind == EQuickWatchValueKind::Int64)
		{
			OutNumber = static_cast<double>(IntVal);
			return true;
		}
		if (Kind == EQuickWatchValueKind::Bool)
		{
			OutNumber = BoolVal ? 1.0 : 0.0;
			return true;
		}
		return false;
	}

	bool EqualsTyped(const FQuickWatchTypedValue& Other, double FloatTolerance = 1e-5) const
	{
		if (Kind != Other.Kind)
		{
			return false;
		}

		switch (Kind)
		{
		case EQuickWatchValueKind::Invalid:
			return true;
		case EQuickWatchValueKind::Bool:
			return BoolVal == Other.BoolVal;
		case EQuickWatchValueKind::Int64:
			return IntVal == Other.IntVal;
		case EQuickWatchValueKind::Double:
			return FMath::IsNearlyEqual(DoubleVal, Other.DoubleVal, FloatTolerance);
		case EQuickWatchValueKind::Vector:
			return VectorVal.Equals(Other.VectorVal, FloatTolerance);
		case EQuickWatchValueKind::Vector2D:
			return Vector2DVal.Equals(Other.Vector2DVal, FloatTolerance);
		case EQuickWatchValueKind::Rotator:
			return RotatorVal.Equals(Other.RotatorVal, FloatTolerance);
		case EQuickWatchValueKind::Quat:
			return QuatVal.Equals(Other.QuatVal, FloatTolerance);
		case EQuickWatchValueKind::Transform:
			return TransformVal.Equals(Other.TransformVal, FloatTolerance);
		case EQuickWatchValueKind::LinearColor:
			return ColorVal.Equals(Other.ColorVal, static_cast<float>(FloatTolerance));
		case EQuickWatchValueKind::Enum:
			return IntVal == Other.IntVal && StringVal == Other.StringVal;
		case EQuickWatchValueKind::ObjectRef:
			return ObjectKeyVal == Other.ObjectKeyVal && StringVal == Other.StringVal;
		case EQuickWatchValueKind::String:
		case EQuickWatchValueKind::Container:
		case EQuickWatchValueKind::Struct:
		default:
			return StringVal == Other.StringVal;
		}
	}
};

// ============================================================================
// Safe, Serializable Object Descriptor (Never Serializes Raw UObject Pointers)
// ============================================================================

enum class EQuickWatchLifecycleState : uint8
{
	Valid = 0,
	PendingKill,
	Destroyed,
	Unloaded
};

struct QUICKWATCH_API FQuickWatchObjectDescriptor
{
	uint32 SessionObjectId = 0;
	FString ObjectName;
	FString DisplayLabel;
	FString ClassName;
	FString OuterName;
	FString ObjectPath;
	FString WorldName;
	FString NetRoleText;
	FString OwnerName;
	bool bIsActor = false;
	bool bHasAuthority = false;
	bool bIsLocallyControlled = false;
	EQuickWatchLifecycleState LifecycleState = EQuickWatchLifecycleState::Valid;

	static FQuickWatchObjectDescriptor FromObject(const UObject* Obj);
};

// ============================================================================
// Numeric Stats & Ring-Buffered Time-Series (For Graphing)
// ============================================================================

struct FQuickWatchNumericStats
{
	bool bHasStats = false;
	double MinValue = 0.0;
	double MaxValue = 0.0;
	double SumValue = 0.0;
	int64 SampleCount = 0;

	void Record(double Value)
	{
		if (!bHasStats)
		{
			MinValue = Value;
			MaxValue = Value;
			SumValue = Value;
			SampleCount = 1;
			bHasStats = true;
		}
		else
		{
			MinValue = FMath::Min(MinValue, Value);
			MaxValue = FMath::Max(MaxValue, Value);
			SumValue += Value;
			++SampleCount;
		}
	}

	double GetAverage() const
	{
		return SampleCount > 0 ? (SumValue / static_cast<double>(SampleCount)) : 0.0;
	}

	void Reset()
	{
		bHasStats = false;
		MinValue = 0.0;
		MaxValue = 0.0;
		SumValue = 0.0;
		SampleCount = 0;
	}
};

struct FQuickWatchNumericSample
{
	double Timestamp = 0.0;
	double Value = 0.0;
};

struct FQuickWatchNumericSeries
{
	TArray<FQuickWatchNumericSample> Samples;
	int32 MaxSamples = 600;
	bool bPaused = false;
	double CurrentValue = 0.0;
	FQuickWatchNumericStats Stats;

	void AddSample(double Timestamp, double Value)
	{
		if (bPaused)
		{
			return;
		}

		CurrentValue = Value;
		Stats.Record(Value);

		if (MaxSamples > 0 && Samples.Num() >= MaxSamples)
		{
			const int32 RemoveCount = (Samples.Num() - MaxSamples) + 1;
			Samples.RemoveAt(0, RemoveCount, EAllowShrinking::No);
		}
		Samples.Add({ Timestamp, Value });
	}

	void Reset()
	{
		Samples.Reset();
		Stats.Reset();
		CurrentValue = 0.0;
	}
};

// ============================================================================
// Watch Entries (Preserving v1.0 Fields + v2.0 Typed Change Detection & Graphs)
// ============================================================================

struct FWatchedPropertyEntry
{
	TWeakObjectPtr<UObject> TargetObject;
	FName PropertyName;
	TArray<FString> PathSegments; // Pre-parsed once to avoid per-frame string splitting
	FString DisplayLabel;
	FString Category = TEXT("General");
	FString OverlayGroup = TEXT("Default");
	FString CachedObjectName;
	FString CachedClassName;
	FString CachedTypeName;
	uint32 TargetUniqueId = 0;

	// Throttled runtime cache
	mutable FString PreviousValue;
	mutable FString LastValue;
	mutable FQuickWatchTypedValue PreviousTypedValue;
	mutable FQuickWatchTypedValue LastTypedValue;
	mutable FText CachedDisplayText;
	mutable double NextSampleTime = 0.0;
	mutable double LastChangedTime = -10.0;
	mutable uint64 ChangeCount = 0;
	mutable bool bInitialized = false;
	mutable bool bGraphEnabled = false;
	mutable EQuickWatchLifecycleState LifecycleState = EQuickWatchLifecycleState::Valid;
	mutable FQuickWatchNumericStats Stats;
	mutable FQuickWatchNumericSeries GraphSeries;
};

struct FWatchedCustomGetterEntry
{
	TWeakObjectPtr<UObject> Owner;
	FName Key;
	FString DisplayLabel;
	FString Category = TEXT("Custom");
	FString OverlayGroup = TEXT("Default");
	TFunction<FString()> Getter;

	mutable FString PreviousValue;
	mutable FString LastValue;
	mutable FText CachedDisplayText;
	mutable double NextSampleTime = 0.0;
	mutable double LastChangedTime = -10.0;
	mutable uint64 ChangeCount = 0;
	mutable bool bInitialized = false;
	mutable FQuickWatchNumericStats Stats;
	mutable FQuickWatchNumericSeries GraphSeries;
};

struct FWatchedManualEntry
{
	FString PreviousValue;
	FString Value;
	FText CachedDisplayText;
	FString Category = TEXT("Values");
	FString OverlayGroup = TEXT("Default");
	FLinearColor Color = FLinearColor(1.f, 1.f, 1.f, 1.f);
	double LastChangedTime = -10.0;
	uint64 ChangeCount = 0;
	mutable FQuickWatchNumericStats Stats;
};

struct FQuickWatchActionEntry
{
	TWeakObjectPtr<UObject> Owner;
	FName Key;
	FString DisplayLabel;
	FString Category = TEXT("General");
	TFunction<void()> Callback;
};

// ============================================================================
// Historical State Timeline (Sampled vs Explicitly Instrumented Distinction)
// ============================================================================

enum class EQuickWatchEventSource : uint8
{
	Sampled = 0,       // Observed via periodic polling/sampling (exact change instant unknown)
	Instrumented       // Captured synchronously via explicit C++/BP instrumentation hook
};

enum class EQuickWatchTimelineEventType : uint8
{
	VariableChange = 0,
	FunctionCall,
	WatchpointTriggered,
	DeveloperEvent,
	ObjectLifecycle,
	RpcEvent,
	Bookmark
};

struct FQuickWatchTimelineEvent
{
	uint64 EventId = 0;
	double TimestampSeconds = 0.0;
	double SessionRelativeSeconds = 0.0;
	EQuickWatchTimelineEventType EventType = EQuickWatchTimelineEventType::VariableChange;
	EQuickWatchEventSource SourceKind = EQuickWatchEventSource::Sampled;
	uint32 ObjectId = 0;
	FString ObjectName;
	FString ClassName;
	FString PropertyOrFunction;
	FString PreviousValue;
	FString CurrentValue;
	FString Message;
	FString Category;
	double DurationMs = 0.0;
};

// ============================================================================
// Conditional Watchpoints
// ============================================================================

enum class EQuickWatchCompareOp : uint8
{
	Equal = 0,
	NotEqual,
	Less,
	LessOrEqual,
	Greater,
	GreaterOrEqual,
	Contains
};

enum class EQuickWatchLogicOp : uint8
{
	And = 0,
	Or
};

struct FQuickWatchConditionClause
{
	TWeakObjectPtr<UObject> TargetObject;
	FString TargetObjectLabel;
	FName PropertyPath;
	TArray<FString> PathSegments;
	EQuickWatchCompareOp Operator = EQuickWatchCompareOp::Less;
	FString ThresholdText;
	double NumericThreshold = 0.0;
	bool bHasNumericThreshold = false;
};

struct FQuickWatchWatchpointRule
{
	uint32 RuleId = 0;
	FString RuleName;
	bool bEnabled = true;
	bool bEdgeTriggered = true;
	bool bNotifyOnTrigger = true;
	double CooldownSeconds = 1.0;
	EQuickWatchLogicOp LogicOp = EQuickWatchLogicOp::And;
	TArray<FQuickWatchConditionClause> Clauses;

	// Runtime evaluation state
	bool bLastConditionMet = false;
	bool bCurrentlyTriggered = false;
	double LastTriggerTime = -100.0;
	uint64 TriggerCount = 0;
	FString LastObservedValue;
};

// ============================================================================
// Function Browser & Selective Function Monitor
// ============================================================================

struct FQuickWatchFunctionParamInfo
{
	FString Name;
	FString TypeName;
	bool bIsOut = false;
	bool bIsRef = false;
	bool bIsReturn = false;
};

struct FQuickWatchFunctionInfo
{
	FName FunctionName;
	FString OwningClassName;
	FString Category;
	FString FlagsSummary;
	TArray<FQuickWatchFunctionParamInfo> Inputs;
	TArray<FQuickWatchFunctionParamInfo> Outputs;
	FString ReturnTypeName;
	bool bIsBlueprintCallable = false;
	bool bIsBlueprintPure = false;
	bool bIsConst = false;
	bool bIsNative = false;
	bool bIsNet = false;
	bool bIsZeroParamCallable = false;
	bool bIsMonitored = false;
	TWeakObjectPtr<UFunction> WeakFunction;
};

struct FQuickWatchFunctionMonitorEntry
{
	FName MonitorKey; // ClassName::FunctionName or FunctionName
	FString FunctionName;
	FString OwningClassName;
	TWeakObjectPtr<UObject> TargetObjectFilter; // Optional: null means all instances
	FString TargetObjectName;
	bool bEnabled = true;
	uint64 InvocationCount = 0;
	double LastTimestamp = 0.0;
	double LastDurationMs = 0.0;
	double TotalDurationMs = 0.0;
	double MaxDurationMs = 0.0;
	double SlowThresholdMs = 1.0;
	FString LastInputsSummary;
	FString LastOutputsSummary;
	FString LastReturnSummary;

	double GetAverageDurationMs() const
	{
		return InvocationCount > 0 ? (TotalDurationMs / static_cast<double>(InvocationCount)) : 0.0;
	}
};

struct FQuickWatchFunctionCallRecord
{
	uint64 RecordId = 0;
	double TimestampSeconds = 0.0;
	FString FunctionName;
	FString OwningClassName;
	uint32 ObjectId = 0;
	FString TargetObjectName;
	double DurationMs = 0.0;
	bool bIsSlow = false;
	FString InputsSummary;
	FString OutputsSummary;
	FString ReturnValueSummary;
};

// ============================================================================
// Object State Snapshots & Comparison
// ============================================================================

struct FQuickWatchSnapshotProperty
{
	FString PropertyPath;
	FString TypeName;
	FString FormattedValue;
	FQuickWatchTypedValue TypedValue;
	bool bIsContainer = false;
	bool bIsObjectRef = false;
	bool bIsReplicated = false;
};

struct FQuickWatchObjectSnapshot
{
	uint32 SnapshotId = 0;
	FString SnapshotName;
	double CapturedTimestamp = 0.0;
	FQuickWatchObjectDescriptor ObjectDesc;
	TArray<FString> ComponentNames;
	TMap<FString, FQuickWatchSnapshotProperty> Properties;
};

enum class EQuickWatchDiffStatus : uint8
{
	Matching = 0,
	Different,
	OnlyInLeft,
	OnlyInRight
};

struct FQuickWatchDiffEntry
{
	FString PropertyPath;
	FString TypeName;
	FString LeftValue;
	FString RightValue;
	EQuickWatchDiffStatus Status = EQuickWatchDiffStatus::Matching;
	bool bIsContainer = false;
	bool bIsComponent = false;
	bool bIsObjectRef = false;
};

struct FQuickWatchObjectDiffResult
{
	FString LeftLabel;
	FString RightLabel;
	FString LeftClassName;
	FString RightClassName;
	bool bSameClass = true;
	int32 MatchingCount = 0;
	int32 DifferentCount = 0;
	int32 MissingCount = 0;
	TArray<FQuickWatchDiffEntry> Entries;
};

// ============================================================================
// Multiplayer Debug Inspector
// ============================================================================

struct FQuickWatchNetInstanceValue
{
	FString WorldLabel; // e.g. "SERVER", "CLIENT 1", "CLIENT 2"
	FString NetRole;
	bool bHasAuthority = false;
	bool bIsLocallyControlled = false;
	FString OwnerConnection;
	FString Value;
	bool bPresent = false;
};

struct FQuickWatchNetPropertyComparison
{
	FString PropertyName;
	FString TypeName;
	TArray<FQuickWatchNetInstanceValue> InstanceValues;
	bool bHasMismatch = false;
};

struct FQuickWatchNetActorSummary
{
	FString ActorClassName;
	FString ActorMatchKey; // Matched across PIE worlds (e.g. ActorName / PlayerName)
	TArray<FQuickWatchNetInstanceValue> Instances;
	TArray<FQuickWatchNetPropertyComparison> ReplicatedProperties;
	int32 MismatchCount = 0;
};

struct FQuickWatchRpcRecord
{
	uint64 RecordId = 0;
	double TimestampSeconds = 0.0;
	FString WorldLabel;
	FString ActorName;
	FString ClassName;
	FString RpcName;
	FString Direction; // "Server", "Client", "NetMulticast"
	FString ParamsSummary;
};

// ============================================================================
// Runtime Overlay Configuration & Global Settings
// ============================================================================

enum class EQuickWatchOverlayCorner : uint8
{
	TopLeft = 0,
	TopRight,
	BottomLeft,
	BottomRight
};

struct FQuickWatchOverlayConfig
{
	bool bOverlayEnabled = true;
	EQuickWatchOverlayCorner Corner = EQuickWatchOverlayCorner::TopLeft;
	int32 FontSize = 10;
	float BackgroundOpacity = 0.92f;
	FLinearColor AccentColor = FLinearColor(0.32f, 0.84f, 1.00f, 1.00f);
	FLinearColor TextColor = FLinearColor(0.95f, 0.97f, 1.00f, 1.00f);
	FLinearColor ChangedColor = FLinearColor(0.35f, 0.94f, 0.58f, 1.00f);
	float RefreshHz = 15.0f;
	FString ActiveGroupFilter; // Empty = show all groups
	FString ObjectOrClassFilter;
	bool bShowObjectNames = true;
	bool bShowClassNames = false;
	bool bShowInlineSparklines = true;
};

enum class EQuickWatchKeyBindTarget : uint8
{
	None,
	ToggleMenu,
	ToggleCallouts,
	CycleFocus
};

struct FQuickWatchKeyChord
{
	FName KeyName = NAME_None;
	bool bCtrl = false;
	bool bShift = false;
	bool bAlt = false;

	FQuickWatchKeyChord() = default;
	FQuickWatchKeyChord(FName InKeyName, bool bInCtrl = false, bool bInShift = false, bool bInAlt = false)
		: KeyName(InKeyName), bCtrl(bInCtrl), bShift(bInShift), bAlt(bInAlt)
	{
	}

	bool IsValid() const
	{
		return !KeyName.IsNone();
	}

	bool Matches(FName PressedKeyName, bool bInCtrl, bool bInShift, bool bInAlt) const
	{
		return IsValid()
			&& PressedKeyName == KeyName
			&& bCtrl == bInCtrl
			&& bShift == bInShift
			&& bAlt == bInAlt;
	}

	FString ToDisplayString() const
	{
		if (!IsValid())
		{
			return TEXT("Unbound");
		}
		FString Out;
		if (bCtrl)  Out += TEXT("Ctrl+");
		if (bShift) Out += TEXT("Shift+");
		if (bAlt)   Out += TEXT("Alt+");
		Out += KeyName.ToString();
		return Out;
	}
};

struct FQuickWatchSettings
{
	float SamplingHz = 15.0f;
	int32 NumericPrecision = 2;
	int32 MaxTimelineEvents = 5000;
	int32 MaxFunctionCallHistory = 2000;
	int32 MaxGraphSamples = 600;
	double MaxRecordingDurationSeconds = 300.0;
	double DefaultSlowFunctionThresholdMs = 1.0;
	bool bRecordLifecycleEvents = true;
	FQuickWatchKeyChord ToggleMenuKey     = FQuickWatchKeyChord(FName(TEXT("F7")));
	FQuickWatchKeyChord ToggleCalloutsKey = FQuickWatchKeyChord(FName(TEXT("F8")));
	FQuickWatchKeyChord CycleFocusKey     = FQuickWatchKeyChord(FName(TEXT("F6")));
	FQuickWatchOverlayConfig OverlayConfig;
};

// ============================================================================
// Session Recording & Self-Performance Telemetry
// ============================================================================

struct FQuickWatchSessionMetadata
{
	FString SchemaVersion = TEXT("2.0");
	FString SessionId;
	FString SessionName;
	FString EngineVersion;
	FString ProjectName;
	FString WorldName;
	FString StartTimeIso;
	double DurationSeconds = 0.0;
	int32 TotalEventsCaptured = 0;
	int32 TotalEventsDropped = 0;
};

struct FQuickWatchSessionData
{
	FQuickWatchSessionMetadata Metadata;
	TArray<FQuickWatchObjectDescriptor> ObservedObjects;
	TArray<FQuickWatchTimelineEvent> TimelineEvents;
	TArray<FQuickWatchFunctionMonitorEntry> FunctionSummaries;
	TArray<FQuickWatchFunctionCallRecord> FunctionCalls;
	TArray<FQuickWatchObjectSnapshot> Snapshots;
};

struct FQuickWatchPerfStats
{
	double LastCaptureTimeMs = 0.0;
	double AvgCaptureTimeMs = 0.0;
	double MaxCaptureTimeMs = 0.0;
	uint64 CaptureSampleCount = 0;
	uint64 EstimatedMemoryBytes = 0;
	uint64 TotalEventsCaptured = 0;
	uint64 TotalEventsDropped = 0;
	int32 ActivePropertyWatches = 0;
	int32 ActiveCustomGetters = 0;
	int32 ActiveFunctionMonitors = 0;
	int32 ActiveWatchpoints = 0;
	int32 ActiveCalloutActors = 0;

	void RecordCaptureTime(double TimeMs)
	{
		LastCaptureTimeMs = TimeMs;
		++CaptureSampleCount;
		MaxCaptureTimeMs = FMath::Max(MaxCaptureTimeMs, TimeMs);
		const double Alpha = (CaptureSampleCount == 1) ? 1.0 : 0.1;
		AvgCaptureTimeMs = FMath::Lerp(AvgCaptureTimeMs, TimeMs, Alpha);
	}

	void Reset()
	{
		LastCaptureTimeMs = 0.0;
		AvgCaptureTimeMs = 0.0;
		MaxCaptureTimeMs = 0.0;
		CaptureSampleCount = 0;
		TotalEventsCaptured = 0;
		TotalEventsDropped = 0;
	}
};

// ============================================================================
// Presets (HUD Pins + World 3D Callouts) - Preserved from v1.0
// ============================================================================

struct FQuickWatchPresetItem
{
	FString TargetMode = TEXT("Player"); // "Player" or "Actor"
	FString ActorQuery;
	FString PropertyPath;
	FString Label;
	FString Category = TEXT("General");
};

struct FQuickWatchPresetCalloutItem
{
	FString TargetMode = TEXT("Class"); // "Class" or "Actor"
	FString TargetQuery;                // Class path/name or Actor label
	FString PropertyPath;
	FString Label;
};

struct FQuickWatchPresetData
{
	TArray<FQuickWatchPresetItem> HudItems;
	TArray<FQuickWatchPresetCalloutItem> CalloutItems;

	int32 TotalCount() const
	{
		return HudItems.Num() + CalloutItems.Num();
	}
};

struct FQuickWatchPresetStore
{
	FString AutoLoadPreset;
	TMap<FString, FQuickWatchPresetData> Presets;
};

// ============================================================================
// World-Space Callout Data Types - Preserved from v1.0
// ============================================================================

struct FQuickWatchActorCalloutRule
{
	TWeakObjectPtr<AActor> TargetActor;
	FName PropertyPath;
	TArray<FString> PathSegments;
	FString DisplayLabel;
};

struct FQuickWatchClassCalloutRule
{
	TWeakObjectPtr<UClass> TargetClass;
	FName PropertyPath;
	TArray<FString> PathSegments;
	FString DisplayLabel;
};

struct FQuickWatchActorValue
{
	FString Value;
	double LastChangedTime = -10.0;
};

struct FQuickWatchActorProblem
{
	FString Message;
	double ReportedTime = 0.0;
};

struct FQuickWatchCalloutRuntimeState
{
	FString LastValue;
	FString FormattedLine;
	double NextSampleTime = 0.0;
	double LastChangedTime = -10.0;
	bool bInitialized = false;
};

// Lightweight C++ value-to-string formatters for QUICK_WATCH_GETTER
namespace QuickWatchDetail
{
	inline FString ToDebugString(const FString& V) { return V; }
	inline FString ToDebugString(const FName& V) { return V.ToString(); }
	inline FString ToDebugString(const FText& V) { return V.ToString(); }
	inline FString ToDebugString(const TCHAR* V) { return V ? FString(V) : TEXT(""); }
	inline FString ToDebugString(bool V) { return V ? TEXT("True") : TEXT("False"); }
	inline FString ToDebugString(float V) { return FString::Printf(TEXT("%.2f"), V); }
	inline FString ToDebugString(double V) { return FString::Printf(TEXT("%.2f"), V); }
	inline FString ToDebugString(int32 V) { return FString::FromInt(V); }
	inline FString ToDebugString(int64 V) { return FString::Printf(TEXT("%lld"), V); }
	inline FString ToDebugString(uint32 V) { return FString::Printf(TEXT("%u"), V); }
	inline FString ToDebugString(const FVector& V) { return V.ToCompactString(); }
	inline FString ToDebugString(const FRotator& V) { return V.ToCompactString(); }
	inline FString ToDebugString(const FVector2D& V) { return FString::Printf(TEXT("X=%.2f Y=%.2f"), V.X, V.Y); }
	inline FString ToDebugString(const FQuat& V) { return V.ToString(); }
	inline FString ToDebugString(const FLinearColor& V) { return V.ToString(); }
	inline FString ToDebugString(const UObject* V) { return IsValid(V) ? V->GetName() : TEXT("<None>"); }

	template <typename T, typename std::enable_if_t<std::is_enum_v<T>, int> = 0>
	inline FString ToDebugString(T V)
	{
		return FString::Printf(TEXT("%lld"), static_cast<long long>(V));
	}
}
