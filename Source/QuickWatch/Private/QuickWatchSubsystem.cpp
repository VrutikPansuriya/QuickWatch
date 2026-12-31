// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/EngineVersion.h"
#include "Misc/Guid.h"
#include "QuickWatch.h"
#include "QuickWatchNetwork.h"
#include "QuickWatchPresets.h"
#include "QuickWatchReflection.h"
#include "QuickWatchSession.h"
#include "SQuickWatchOverlay.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogQuickWatch, Log, All);

#if !UE_BUILD_SHIPPING

static bool IsQuickWatchModifierOnlyKey(const FKey& Key)
{
	return Key == EKeys::LeftControl || Key == EKeys::RightControl
		|| Key == EKeys::LeftShift || Key == EKeys::RightShift
		|| Key == EKeys::LeftAlt || Key == EKeys::RightAlt
		|| Key == EKeys::LeftCommand || Key == EKeys::RightCommand;
}

class FQuickWatchInputProcessor : public IInputProcessor
{
public:
	explicit FQuickWatchInputProcessor(UQuickWatchSubsystem* InSubsystem)
		: WeakSubsystem(InSubsystem)
	{
	}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.IsRepeat())
		{
			return false;
		}

		UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
		UWorld* World = Sub ? Sub->GetWorld() : nullptr;
		if (!World || !World->GetGameViewport())
		{
			return false;
		}

		const FKey Key = InKeyEvent.GetKey();
		const bool bCtrl = InKeyEvent.IsControlDown();
		const bool bShift = InKeyEvent.IsShiftDown();
		const bool bAlt = InKeyEvent.IsAltDown();

		// 1. Live Keybind Capture Mode (triggered from Settings -> Bind Key...)
		const EQuickWatchKeyBindTarget CaptureTarget = Sub->GetPendingKeyBindTarget();
		if (CaptureTarget != EQuickWatchKeyBindTarget::None)
		{
			if (IsQuickWatchModifierOnlyKey(Key))
			{
				return true;
			}
			if (Key == EKeys::Escape)
			{
				Sub->CancelKeyBindCapture();
				return true;
			}

			Sub->SetKeyBindChord(CaptureTarget, FQuickWatchKeyChord(Key.GetFName(), bCtrl, bShift, bAlt), true);
			Sub->CancelKeyBindCapture();
			return true;
		}

		// 2. Interactive Aim Picker keyboard controls (Enter/Space to confirm, Esc to cancel)
		if (Sub->IsAimPickActive())
		{
			if (Key == EKeys::Escape)
			{
				Sub->CancelAimPick();
				return true;
			}
			if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
			{
				Sub->ConfirmAimPick();
				return true;
			}
		}

		// 3. Match Configured Hotkeys (single key or Ctrl/Shift/Alt combinations)
		const FName PressedName = Key.GetFName();
		const FQuickWatchSettings& Cfg = Sub->GetSettings();

		if (Cfg.ToggleMenuKey.Matches(PressedName, bCtrl, bShift, bAlt))
		{
			Sub->ToggleMenuInternal();
			return true;
		}
		if (Cfg.ToggleCalloutsKey.Matches(PressedName, bCtrl, bShift, bAlt))
		{
			Sub->ToggleWorldCalloutsInternal();
			return true;
		}
		if (Cfg.CycleFocusKey.Matches(PressedName, bCtrl, bShift, bAlt))
		{
			Sub->CycleFocusedCalloutActorInternal();
			return true;
		}
		return false;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
		if (!Sub || !Sub->IsAimPickActive())
		{
			return false;
		}

		if ((FPlatformTime::Seconds() - Sub->GetAimPickActivatedTime()) < 0.15)
		{
			return false;
		}

		const FKey Btn = MouseEvent.GetEffectingButton();
		if (Btn != EKeys::LeftMouseButton && Btn != EKeys::RightMouseButton)
		{
			return false;
		}

		UWorld* World = Sub->GetWorld();
		UGameViewportClient* VP = World ? World->GetGameViewport() : nullptr;
		TSharedPtr<SViewport> VpWidget = VP ? VP->GetGameViewportWidget() : nullptr;
		if (!VP || !VpWidget.IsValid())
		{
			return false;
		}

		const FVector2D ScreenPos = MouseEvent.GetScreenSpacePosition();
		const bool bViewportCaptured = (VP->Viewport != nullptr && VP->Viewport->HasMouseCapture());
		bool bClickInGameViewport = bViewportCaptured;
		if (!bClickInGameViewport)
		{
			const FWidgetPath PathUnderMouse = SlateApp.LocateWindowUnderMouse(ScreenPos, SlateApp.GetInteractiveTopLevelWindows(), false);
			TSharedPtr<SWindow> WindowUnderMouse = PathUnderMouse.IsValid() ? TSharedPtr<SWindow>(PathUnderMouse.GetWindow()) : nullptr;
			TSharedPtr<SWindow> ViewportWindow = SlateApp.FindWidgetWindow(VpWidget.ToSharedRef());
			bClickInGameViewport = WindowUnderMouse.IsValid()
				&& WindowUnderMouse == ViewportWindow
				&& VpWidget->GetCachedGeometry().IsUnderLocation(ScreenPos);
		}

		if (!bClickInGameViewport)
		{
			return false;
		}

		if (Btn == EKeys::LeftMouseButton)
		{
			Sub->UpdateAimPickTrace();
			Sub->ConfirmAimPick();
			return true;
		}
		if (Btn == EKeys::RightMouseButton)
		{
			Sub->CancelAimPick();
			return true;
		}
		return false;
	}

private:
	TWeakObjectPtr<UQuickWatchSubsystem> WeakSubsystem;
};

#endif

UQuickWatchSubsystem::~UQuickWatchSubsystem() = default;

bool UQuickWatchSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
#endif
}

void UQuickWatchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

#if !UE_BUILD_SHIPPING
	QuickWatchSession::LoadSettings(Settings);
	SampleIntervalSeconds = 1.0 / FMath::Clamp(static_cast<double>(Settings.SamplingHz), 1.0, 60.0);
	bVisible = Settings.OverlayConfig.bOverlayEnabled;

	QuickWatchPresets::LoadStore(PresetStore);
	RegisterActorSpawnedHandler();

	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FQuickWatchInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UQuickWatchSubsystem::HandleCoreTicker),
		0.0f
	);
#endif
}

void UQuickWatchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

#if !UE_BUILD_SHIPPING
	EnsureOverlayCreated();

#if WITH_EDITOR
	// Attach the dockable Editor tab immediately during BeginPlay (before Slate paints the first PIE frame)
	// so it never swaps in mid-Tick with unlaid-out geometry.
	FQuickWatchModule::AttachToSubsystem(this);
#endif

	if (!PresetStore.AutoLoadPreset.IsEmpty())
	{
		AutoLoadAttempts = 0;
		InWorld.GetTimerManager().SetTimer(
			AutoLoadTimerHandle,
			FTimerDelegate::CreateUObject(this, &UQuickWatchSubsystem::TryAutoLoadPreset),
			0.15f,
			true
		);
	}
#endif
}

void UQuickWatchSubsystem::Deinitialize()
{
	bIsDeinitializing = true;

#if !UE_BUILD_SHIPPING
	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoLoadTimerHandle);
		if (ActorSpawnedHandle.IsValid())
		{
			World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
			ActorSpawnedHandle.Reset();
		}
	}

	if (FSlateApplication::IsInitialized() && InputProcessor.IsValid())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
		InputProcessor.Reset();
	}

#if WITH_EDITOR
	// Synchronously detach the Editor SDockTab BEFORE destroying OverlayWidget so Slate never paints
	// or unfocuses child widgets referencing OverlayWidget's member brushes or 'this' pointer.
	FQuickWatchModule::DetachFromSubsystem(this);
#endif

	if (OverlayWidget.IsValid())
	{
		OverlayWidget->DestroyDebugSuiteWindow();
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* Viewport = World->GetGameViewport())
			{
				Viewport->RemoveViewportWidgetContent(OverlayWidget.ToSharedRef());
			}
		}
		OverlayWidget.Reset();
	}
#endif

	WatchedProperties.Empty();
	CustomGetters.Empty();
	ManualValues.Empty();
	RegisteredActions.Empty();
	TimelineEvents.Empty();
	WatchpointRules.Empty();
	FunctionMonitors.Empty();
	FunctionCallHistory.Empty();
	RpcHistory.Empty();
	StoredSnapshots.Empty();
	ObservedObjectsMap.Empty();
	ActorCalloutRules.Empty();
	ClassCalloutRules.Empty();
	ActorCalloutValues.Empty();
	ActorCalloutProblems.Empty();
	CalloutRuntimeStates.Empty();
	CachedCalloutActors.Empty();
	FocusedCalloutActor.Reset();
	bAimPickActive = false;
	bAimPickHasHit = false;
	AimPickHoveredActor.Reset();
	AimPickHoveredComponentName.Empty();
	Super::Deinitialize();
}

bool UQuickWatchSubsystem::HandleCoreTicker(float DeltaTime)
{
#if !UE_BUILD_SHIPPING
	const double Now = FPlatformTime::Seconds();
	StepSampling(Now);
	if (bAimPickActive)
	{
		UpdateAimPickTrace();
	}
	return true;
#else
	return false;
#endif
}

void UQuickWatchSubsystem::SetAimPickActive(bool bActive)
{
#if !UE_BUILD_SHIPPING
	bAimPickActive = bActive;
	bAimPickHasHit = false;
	AimPickHoveredActor.Reset();
	AimPickHoveredComponentName.Empty();
	AimPickHitDistance = 0.0f;
	if (bAimPickActive)
	{
		AimPickActivatedTime = FPlatformTime::Seconds();
		UpdateAimPickTrace();
	}
#endif
}

void UQuickWatchSubsystem::CancelAimPick()
{
#if !UE_BUILD_SHIPPING
	SetAimPickActive(false);
#endif
}

void UQuickWatchSubsystem::ConfirmAimPick()
{
#if !UE_BUILD_SHIPPING
	AActor* Picked = AimPickHoveredActor.Get();
	UWorld* World = GetWorld();
	if (IsValid(Picked))
	{
		if (OverlayWidget.IsValid())
		{
			OverlayWidget->SelectActorExternal(Picked);
		}
		if (World)
		{
			FVector Origin = FVector::ZeroVector;
			FVector Extent = FVector::ZeroVector;
			Picked->GetActorBounds(true, Origin, Extent);
			if (Extent.IsNearlyZero() || Extent.GetMax() > 1500.0)
			{
				Origin = AimPickHitLocation;
				Extent = FVector(45.0);
			}
			DrawDebugBox(World, Origin, Extent + FVector(4.0), FColor(89, 245, 148), false, 0.65f, SDPG_Foreground, 3.0f);
		}
	}
	SetAimPickActive(false);
#endif
}

void UQuickWatchSubsystem::UpdateAimPickTrace()
{
#if !UE_BUILD_SHIPPING
	bAimPickHasHit = false;
	AimPickHoveredActor.Reset();
	AimPickHoveredComponentName.Empty();
	AimPickHitDistance = 0.0f;

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UGameViewportClient* VP = World ? World->GetGameViewport() : nullptr;
	if (!World || !PC || !VP)
	{
		return;
	}

	FVector2D ViewportSize = FVector2D::ZeroVector;
	VP->GetViewportSize(ViewportSize);
	if (ViewportSize.X <= 1.0 || ViewportSize.Y <= 1.0)
	{
		return;
	}

	// Dual-mode aiming: trace under free cursor when hovering the game viewport, otherwise viewport center crosshair
	FVector2D AimPos = ViewportSize * 0.5;
	const bool bViewportCaptured = (VP->Viewport != nullptr && VP->Viewport->HasMouseCapture());
	if (!bViewportCaptured && FSlateApplication::IsInitialized())
	{
		TSharedPtr<SViewport> VpWidget = VP->GetGameViewportWidget();
		const FVector2D CursorScreenPos = FSlateApplication::Get().GetCursorPos();
		const FWidgetPath PathUnderMouse = FSlateApplication::Get().LocateWindowUnderMouse(CursorScreenPos, FSlateApplication::Get().GetInteractiveTopLevelWindows(), false);
		TSharedPtr<SWindow> WindowUnderMouse = PathUnderMouse.IsValid() ? TSharedPtr<SWindow>(PathUnderMouse.GetWindow()) : nullptr;
		TSharedPtr<SWindow> ViewportWindow = VpWidget.IsValid() ? FSlateApplication::Get().FindWidgetWindow(VpWidget.ToSharedRef()) : nullptr;
		FVector2D MouseViewportPos = FVector2D::ZeroVector;
		if (WindowUnderMouse.IsValid()
			&& WindowUnderMouse == ViewportWindow
			&& VP->GetMousePosition(MouseViewportPos)
			&& MouseViewportPos.X >= 0.0 && MouseViewportPos.X <= ViewportSize.X
			&& MouseViewportPos.Y >= 0.0 && MouseViewportPos.Y <= ViewportSize.Y)
		{
			AimPos = MouseViewportPos;
		}
	}
	AimPickScreenPos = AimPos;

	FVector RayOrigin = FVector::ZeroVector;
	FVector RayDir = FVector::ForwardVector;
	if (!PC->DeprojectScreenPositionToWorld(static_cast<float>(AimPos.X), static_cast<float>(AimPos.Y), RayOrigin, RayDir))
	{
		FRotator CamRot;
		PC->GetPlayerViewPoint(RayOrigin, CamRot);
		RayDir = CamRot.Vector();
	}

	const bool bIncludePlayer = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsShiftDown();
	FCollisionQueryParams Params(FName(TEXT("QuickWatchAimPick")), false);
	if (!bIncludePlayer && IsValid(PC->GetPawn()))
	{
		Params.AddIgnoredActor(PC->GetPawn());
	}

	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, RayOrigin, RayOrigin + RayDir * 25000.0, ECC_Visibility, Params) && IsValid(Hit.GetActor()))
	{
		AActor* HitActor = Hit.GetActor();
		bAimPickHasHit = true;
		AimPickHoveredActor = HitActor;
		AimPickHitLocation = Hit.ImpactPoint;
		AimPickHitNormal = Hit.ImpactNormal;
		AimPickHitDistance = Hit.Distance;
		AimPickHoveredComponentName = Hit.GetComponent() ? Hit.GetComponent()->GetName() : TEXT("Root");

		// 3D wireframe bounding box highlight (falls back to hit component bounds for huge actors like Floor)
		FVector BoxOrigin = FVector::ZeroVector;
		FVector BoxExtent = FVector::ZeroVector;
		HitActor->GetActorBounds(true, BoxOrigin, BoxExtent);
		if (BoxExtent.IsNearlyZero() || BoxExtent.GetMax() > 1500.0)
		{
			if (const UPrimitiveComponent* HitComp = Hit.GetComponent())
			{
				BoxOrigin = HitComp->Bounds.Origin;
				BoxExtent = HitComp->Bounds.BoxExtent;
			}
		}

		if (!BoxExtent.IsNearlyZero() && BoxExtent.GetMax() <= 2500.0)
		{
			DrawDebugBox(World, BoxOrigin, BoxExtent + FVector(3.0), FColor(82, 214, 255), false, -1.0f, SDPG_Foreground, 2.5f);
		}
		DrawDebugPoint(World, Hit.ImpactPoint, 10.0f, FColor(255, 196, 61), false, -1.0f, SDPG_Foreground);
		DrawDebugLine(World, Hit.ImpactPoint, Hit.ImpactPoint + Hit.ImpactNormal * 28.0, FColor(255, 196, 61), false, -1.0f, SDPG_Foreground, 2.0f);
	}
#endif
}

void UQuickWatchSubsystem::StepSampling(double CurrentTimeSeconds)
{
#if !UE_BUILD_SHIPPING
	if (bFrozen)
	{
		return;
	}

	// Track recording duration & enforce MaxRecordingDurationSeconds
	if (bIsRecording && !bRecordingPaused)
	{
		if (LastRecordingTickTime > 0.0)
		{
			AccumulatedRecordingSeconds += FMath::Max(0.0, CurrentTimeSeconds - LastRecordingTickTime);
		}
		LastRecordingTickTime = CurrentTimeSeconds;

		if (Settings.MaxRecordingDurationSeconds > 0.0 && AccumulatedRecordingSeconds >= Settings.MaxRecordingDurationSeconds)
		{
			StopRecordingInternal();
		}
	}

	const bool bHasWork = WatchedProperties.Num() > 0 || CustomGetters.Num() > 0 || WatchpointRules.Num() > 0;
	if (!bHasWork)
	{
		PruneInvalidEntriesIfNeeded(CurrentTimeSeconds);
		return;
	}

	const double StartTime = FPlatformTime::Seconds();
	const int32 Precision = GetNumericPrecision();

	// 1. Sample Watched Properties using typed comparison
	for (FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		if (Entry.bInitialized && CurrentTimeSeconds < Entry.NextSampleTime)
		{
			continue;
		}
		Entry.NextSampleTime = CurrentTimeSeconds + SampleIntervalSeconds;

		UObject* Target = Entry.TargetObject.Get();
		if (!IsValid(Target))
		{
			if (Entry.LifecycleState == EQuickWatchLifecycleState::Valid)
			{
				Entry.LifecycleState = EQuickWatchLifecycleState::Destroyed;
				Entry.PreviousValue = Entry.LastValue;
				Entry.LastValue = TEXT("<Destroyed>");
				Entry.CachedDisplayText = FText::FromString(Entry.LastValue);
				Entry.LastChangedTime = CurrentTimeSeconds;

				if (!bTimelinePaused)
				{
					FQuickWatchTimelineEvent Ev;
					Ev.EventType = EQuickWatchTimelineEventType::ObjectLifecycle;
					Ev.SourceKind = EQuickWatchEventSource::Sampled;
					Ev.ObjectId = Entry.TargetUniqueId;
					Ev.ObjectName = Entry.CachedObjectName;
					Ev.ClassName = Entry.CachedClassName;
					Ev.PropertyOrFunction = Entry.PropertyName.ToString();
					Ev.PreviousValue = Entry.PreviousValue;
					Ev.CurrentValue = TEXT("<Destroyed>");
					Ev.Message = TEXT("Watched object became invalid/destroyed");
					Ev.Category = Entry.Category;
					PushTimelineEvent(MoveTemp(Ev));
				}
			}
			continue;
		}

		Entry.LifecycleState = EQuickWatchLifecycleState::Valid;

		FQuickWatchTypedValue NewTyped;
		QuickWatchReflection::ReadTypedValueBySegments(Target, Entry.PathSegments, NewTyped, Precision);

		const bool bChanged = !Entry.bInitialized || !Entry.LastTypedValue.EqualsTyped(NewTyped);
		const FString Formatted = bChanged
			? QuickWatchReflection::FormatTypedValue(NewTyped, Precision)
			: Entry.LastValue;

		if (Entry.bInitialized && bChanged)
		{
			Entry.PreviousTypedValue = Entry.LastTypedValue;
			Entry.PreviousValue = Entry.LastValue;
			Entry.LastChangedTime = CurrentTimeSeconds;
			++Entry.ChangeCount;

			if (!bTimelinePaused)
			{
				FQuickWatchTimelineEvent Ev;
				Ev.EventType = EQuickWatchTimelineEventType::VariableChange;
				Ev.SourceKind = EQuickWatchEventSource::Sampled;
				Ev.ObjectId = Entry.TargetUniqueId;
				Ev.ObjectName = Entry.CachedObjectName;
				Ev.ClassName = Entry.CachedClassName;
				Ev.PropertyOrFunction = Entry.PropertyName.ToString();
				Ev.PreviousValue = Entry.PreviousValue;
				Ev.CurrentValue = Formatted;
				Ev.Category = Entry.Category;
				PushTimelineEvent(MoveTemp(Ev));
			}
		}

		if (bChanged)
		{
			Entry.LastTypedValue = NewTyped;
			Entry.LastValue = Formatted;
			Entry.CachedDisplayText = FText::FromString(Formatted);
			if (Entry.CachedTypeName.IsEmpty())
			{
				Entry.CachedTypeName = NewTyped.TypeName;
			}
		}

		double NumVal = 0.0;
		if (NewTyped.TryGetNumeric(NumVal))
		{
			Entry.Stats.Record(NumVal);
			if (Entry.bGraphEnabled)
			{
				Entry.GraphSeries.MaxSamples = Settings.MaxGraphSamples;
				Entry.GraphSeries.AddSample(CurrentTimeSeconds, NumVal);
			}
		}

		Entry.bInitialized = true;
	}

	// 2. Sample Custom Getters
	for (FWatchedCustomGetterEntry& GetterEntry : CustomGetters)
	{
		if (GetterEntry.bInitialized && CurrentTimeSeconds < GetterEntry.NextSampleTime)
		{
			continue;
		}
		GetterEntry.NextSampleTime = CurrentTimeSeconds + SampleIntervalSeconds;

		if (!GetterEntry.Owner.IsExplicitlyNull() && !GetterEntry.Owner.IsValid())
		{
			continue;
		}

		const FString Val = GetterEntry.Getter ? GetterEntry.Getter() : TEXT("");
		if (!GetterEntry.bInitialized || Val != GetterEntry.LastValue)
		{
			if (GetterEntry.bInitialized)
			{
				GetterEntry.PreviousValue = GetterEntry.LastValue;
				GetterEntry.LastChangedTime = CurrentTimeSeconds;
				++GetterEntry.ChangeCount;
			}
			GetterEntry.LastValue = Val;
			GetterEntry.CachedDisplayText = FText::FromString(Val);
		}

		double NumVal = 0.0;
		if (QuickWatchReflection::TryExtractLeadingNumber(Val, NumVal))
		{
			GetterEntry.Stats.Record(NumVal);
			GetterEntry.GraphSeries.MaxSamples = Settings.MaxGraphSamples;
			GetterEntry.GraphSeries.AddSample(CurrentTimeSeconds, NumVal);
		}
		GetterEntry.bInitialized = true;
	}

	// 3. Evaluate Conditional Watchpoints
	EvaluateWatchpoints(CurrentTimeSeconds);

	// 4. Prune dead entries & update self-telemetry
	PruneInvalidEntriesIfNeeded(CurrentTimeSeconds);

	const double ElapsedMs = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	PerfStats.RecordCaptureTime(ElapsedMs);
	PerfStats.ActivePropertyWatches = WatchedProperties.Num();
	PerfStats.ActiveCustomGetters = CustomGetters.Num();
	PerfStats.ActiveFunctionMonitors = FunctionMonitors.Num();
	PerfStats.ActiveWatchpoints = WatchpointRules.Num();
	PerfStats.ActiveCalloutActors = CachedCalloutActors.Num();
#endif
}

bool UQuickWatchSubsystem::EvaluateClause(const FQuickWatchConditionClause& Clause, FString& OutObservedText) const
{
	UObject* Target = Clause.TargetObject.Get();
	if (!IsValid(Target))
	{
		OutObservedText = TEXT("<Invalid>");
		return false;
	}

	FQuickWatchTypedValue Val;
	if (!QuickWatchReflection::ReadTypedValueBySegments(Target, Clause.PathSegments, Val, GetNumericPrecision()))
	{
		OutObservedText = Val.StringVal;
		return false;
	}

	OutObservedText = QuickWatchReflection::FormatTypedValue(Val, GetNumericPrecision());

	double NumVal = 0.0;
	if (Clause.bHasNumericThreshold && Val.TryGetNumeric(NumVal))
	{
		switch (Clause.Operator)
		{
		case EQuickWatchCompareOp::Equal: return FMath::IsNearlyEqual(NumVal, Clause.NumericThreshold, 1e-4);
		case EQuickWatchCompareOp::NotEqual: return !FMath::IsNearlyEqual(NumVal, Clause.NumericThreshold, 1e-4);
		case EQuickWatchCompareOp::Less: return NumVal < Clause.NumericThreshold;
		case EQuickWatchCompareOp::LessOrEqual: return NumVal <= Clause.NumericThreshold;
		case EQuickWatchCompareOp::Greater: return NumVal > Clause.NumericThreshold;
		case EQuickWatchCompareOp::GreaterOrEqual: return NumVal >= Clause.NumericThreshold;
		case EQuickWatchCompareOp::Contains: return OutObservedText.Contains(Clause.ThresholdText, ESearchCase::IgnoreCase);
		default: return false;
		}
	}

	switch (Clause.Operator)
	{
	case EQuickWatchCompareOp::Equal:
		return OutObservedText.Equals(Clause.ThresholdText, ESearchCase::IgnoreCase);
	case EQuickWatchCompareOp::NotEqual:
		return !OutObservedText.Equals(Clause.ThresholdText, ESearchCase::IgnoreCase);
	case EQuickWatchCompareOp::Contains:
		return OutObservedText.Contains(Clause.ThresholdText, ESearchCase::IgnoreCase);
	default:
		return false;
	}
}

void UQuickWatchSubsystem::EvaluateWatchpoints(double CurrentTime)
{
	for (FQuickWatchWatchpointRule& Rule : WatchpointRules)
	{
		if (!Rule.bEnabled || Rule.Clauses.Num() == 0)
		{
			Rule.bCurrentlyTriggered = false;
			continue;
		}

		bool bConditionMet = (Rule.LogicOp == EQuickWatchLogicOp::And);
		FString ObservedSummary;

		for (int32 Idx = 0; Idx < Rule.Clauses.Num(); ++Idx)
		{
			FString ClauseObs;
			const bool bClauseOk = EvaluateClause(Rule.Clauses[Idx], ClauseObs);
			if (Idx > 0) ObservedSummary += TEXT(" | ");
			ObservedSummary += FString::Printf(TEXT("%s=%s"), *Rule.Clauses[Idx].PropertyPath.ToString(), *ClauseObs);

			if (Rule.LogicOp == EQuickWatchLogicOp::And)
			{
				bConditionMet = bConditionMet && bClauseOk;
			}
			else
			{
				bConditionMet = bConditionMet || bClauseOk;
			}
		}

		Rule.LastObservedValue = ObservedSummary;
		Rule.bCurrentlyTriggered = bConditionMet;

		const bool bEdgeOk = !Rule.bEdgeTriggered || !Rule.bLastConditionMet;
		const bool bCooldownOk = (CurrentTime - Rule.LastTriggerTime) >= Rule.CooldownSeconds;

		if (bConditionMet && bEdgeOk && bCooldownOk)
		{
			Rule.LastTriggerTime = CurrentTime;
			++Rule.TriggerCount;

			const FQuickWatchConditionClause& FirstClause = Rule.Clauses[0];
			UObject* FirstTarget = FirstClause.TargetObject.Get();

			FQuickWatchTimelineEvent Ev;
			Ev.EventType = EQuickWatchTimelineEventType::WatchpointTriggered;
			Ev.SourceKind = EQuickWatchEventSource::Sampled;
			Ev.ObjectId = IsValid(FirstTarget) ? FirstTarget->GetUniqueID() : 0;
			Ev.ObjectName = IsValid(FirstTarget) ? FirstTarget->GetName() : FirstClause.TargetObjectLabel;
			Ev.ClassName = IsValid(FirstTarget) ? FirstTarget->GetClass()->GetName() : TEXT("");
			Ev.PropertyOrFunction = FirstClause.PropertyPath.ToString();
			Ev.CurrentValue = ObservedSummary;
			Ev.Message = FString::Printf(TEXT("Watchpoint '%s' triggered"), *Rule.RuleName);
			Ev.Category = TEXT("Watchpoint");
			PushTimelineEvent(MoveTemp(Ev));

			if (Rule.bNotifyOnTrigger)
			{
				UE_LOG(LogQuickWatch, Warning, TEXT("QuickWatch Watchpoint [%s]: %s"), *Rule.RuleName, *ObservedSummary);
			}
		}

		Rule.bLastConditionMet = bConditionMet;
	}
}

void UQuickWatchSubsystem::TrackObservedObject(const UObject* Obj)
{
	if (!IsValid(Obj))
	{
		return;
	}
	const uint32 ObjId = Obj->GetUniqueID();
	if (!ObservedObjectsMap.Contains(ObjId))
	{
		ObservedObjectsMap.Add(ObjId, FQuickWatchObjectDescriptor::FromObject(Obj));
	}
}

void UQuickWatchSubsystem::PushTimelineEvent(FQuickWatchTimelineEvent&& Event)
{
	const double Now = FPlatformTime::Seconds();
	Event.EventId = NextEventId++;
	Event.TimestampSeconds = Now;
	Event.SessionRelativeSeconds = (SessionStartTimeSeconds > 0.0) ? FMath::Max(0.0, Now - SessionStartTimeSeconds) : 0.0;

	const int32 MaxCap = FMath::Max(100, Settings.MaxTimelineEvents);
	if (TimelineEvents.Num() >= MaxCap)
	{
		const int32 DropCount = (TimelineEvents.Num() - MaxCap) + 1;
		TimelineEvents.RemoveAt(0, DropCount, EAllowShrinking::No);
		PerfStats.TotalEventsDropped += static_cast<uint64>(DropCount);
	}

	TimelineEvents.Add(MoveTemp(Event));
	++PerfStats.TotalEventsCaptured;
}

void UQuickWatchSubsystem::AddBookmarkInternal(const FString& Label)
{
	FQuickWatchTimelineEvent Ev;
	Ev.EventType = EQuickWatchTimelineEventType::Bookmark;
	Ev.SourceKind = EQuickWatchEventSource::Instrumented;
	Ev.PropertyOrFunction = TEXT("Bookmark");
	Ev.Message = Label.IsEmpty() ? FString::Printf(TEXT("Bookmark #%llu"), NextEventId) : Label;
	Ev.Category = TEXT("Bookmark");
	PushTimelineEvent(MoveTemp(Ev));
}

void UQuickWatchSubsystem::ClearTimeline()
{
	TimelineEvents.Reset();
}

uint32 UQuickWatchSubsystem::AddWatchpointRule(FQuickWatchWatchpointRule&& Rule)
{
	Rule.RuleId = NextWatchpointId++;
	for (FQuickWatchConditionClause& C : Rule.Clauses)
	{
		QuickWatchReflection::ParsePathSegments(C.PropertyPath, C.PathSegments);
		double ParsedNum = 0.0;
		C.bHasNumericThreshold = QuickWatchReflection::TryExtractLeadingNumber(C.ThresholdText, ParsedNum);
		C.NumericThreshold = ParsedNum;
		if (UObject* Obj = C.TargetObject.Get())
		{
			C.TargetObjectLabel = Obj->GetName();
			TrackObservedObject(Obj);
		}
	}
	WatchpointRules.Add(MoveTemp(Rule));
	return WatchpointRules.Last().RuleId;
}

bool UQuickWatchSubsystem::RemoveWatchpointRule(uint32 RuleId)
{
	return WatchpointRules.RemoveAll([RuleId](const FQuickWatchWatchpointRule& R) { return R.RuleId == RuleId; }) > 0;
}

void UQuickWatchSubsystem::SetWatchpointEnabled(uint32 RuleId, bool bEnabled)
{
	for (FQuickWatchWatchpointRule& R : WatchpointRules)
	{
		if (R.RuleId == RuleId)
		{
			R.bEnabled = bEnabled;
			return;
		}
	}
}

void UQuickWatchSubsystem::ClearWatchpoints()
{
	WatchpointRules.Reset();
}

static FName MakeFunctionMonitorKey(const FString& ClassName, const FString& FunctionName)
{
	return FName(*(ClassName + TEXT("::") + FunctionName));
}

void UQuickWatchSubsystem::EnableFunctionMonitor(const FString& ClassName, const FString& FunctionName, UObject* OptionalTargetFilter, double SlowThresholdMs)
{
	if (FunctionName.IsEmpty()) return;
	const FName Key = MakeFunctionMonitorKey(ClassName, FunctionName);
	FQuickWatchFunctionMonitorEntry& Entry = FunctionMonitors.FindOrAdd(Key);
	Entry.MonitorKey = Key;
	Entry.OwningClassName = ClassName;
	Entry.FunctionName = FunctionName;
	Entry.TargetObjectFilter = OptionalTargetFilter;
	Entry.TargetObjectName = IsValid(OptionalTargetFilter) ? OptionalTargetFilter->GetName() : TEXT("All Instances");
	Entry.bEnabled = true;
	Entry.SlowThresholdMs = (SlowThresholdMs > 0.0) ? SlowThresholdMs : Settings.DefaultSlowFunctionThresholdMs;
}

void UQuickWatchSubsystem::DisableFunctionMonitor(const FString& ClassName, const FString& FunctionName)
{
	const FName Key = MakeFunctionMonitorKey(ClassName, FunctionName);
	FunctionMonitors.Remove(Key);
}

bool UQuickWatchSubsystem::IsFunctionMonitored(const FString& ClassName, const FString& FunctionName) const
{
	const FName Key = MakeFunctionMonitorKey(ClassName, FunctionName);
	if (const FQuickWatchFunctionMonitorEntry* Found = FunctionMonitors.Find(Key))
	{
		return Found->bEnabled;
	}
	return false;
}

void UQuickWatchSubsystem::RecordFunctionCallInternal(
	UObject* TargetObject,
	const FString& ClassName,
	const FString& FunctionName,
	double DurationMs,
	const FString& InputsSummary,
	const FString& OutputsSummary,
	const FString& ReturnSummary)
{
	if (FunctionName.IsEmpty()) return;

	const FString ResolvedClass = !ClassName.IsEmpty()
		? ClassName
		: (IsValid(TargetObject) ? TargetObject->GetClass()->GetName() : TEXT("Unknown"));

	const FName Key = MakeFunctionMonitorKey(ResolvedClass, FunctionName);
	FQuickWatchFunctionMonitorEntry& Entry = FunctionMonitors.FindOrAdd(Key);
	if (Entry.FunctionName.IsEmpty())
	{
		Entry.MonitorKey = Key;
		Entry.OwningClassName = ResolvedClass;
		Entry.FunctionName = FunctionName;
		Entry.SlowThresholdMs = Settings.DefaultSlowFunctionThresholdMs;
	}

	if (!Entry.bEnabled)
	{
		return;
	}

	if (UObject* FilterObj = Entry.TargetObjectFilter.Get())
	{
		if (TargetObject != FilterObj)
		{
			return;
		}
	}

	const double Now = FPlatformTime::Seconds();
	++Entry.InvocationCount;
	Entry.LastTimestamp = Now;
	Entry.LastDurationMs = DurationMs;
	Entry.TotalDurationMs += DurationMs;
	Entry.MaxDurationMs = FMath::Max(Entry.MaxDurationMs, DurationMs);
	Entry.LastInputsSummary = InputsSummary;
	Entry.LastOutputsSummary = OutputsSummary;
	Entry.LastReturnSummary = ReturnSummary;

	if (IsValid(TargetObject))
	{
		TrackObservedObject(TargetObject);
	}

	FQuickWatchFunctionCallRecord Rec;
	Rec.RecordId = NextFunctionRecordId++;
	Rec.TimestampSeconds = Now;
	Rec.FunctionName = FunctionName;
	Rec.OwningClassName = ResolvedClass;
	Rec.ObjectId = IsValid(TargetObject) ? TargetObject->GetUniqueID() : 0;
	Rec.TargetObjectName = IsValid(TargetObject) ? TargetObject->GetName() : TEXT("<Global>");
	Rec.DurationMs = DurationMs;
	Rec.bIsSlow = DurationMs >= Entry.SlowThresholdMs;
	Rec.InputsSummary = InputsSummary;
	Rec.OutputsSummary = OutputsSummary;
	Rec.ReturnValueSummary = ReturnSummary;

	const int32 MaxHist = FMath::Max(100, Settings.MaxFunctionCallHistory);
	if (FunctionCallHistory.Num() >= MaxHist)
	{
		FunctionCallHistory.RemoveAt(0, (FunctionCallHistory.Num() - MaxHist) + 1, EAllowShrinking::No);
	}
	FunctionCallHistory.Add(Rec);

	if (!bTimelinePaused)
	{
		FQuickWatchTimelineEvent Ev;
		Ev.EventType = EQuickWatchTimelineEventType::FunctionCall;
		Ev.SourceKind = EQuickWatchEventSource::Instrumented;
		Ev.ObjectId = Rec.ObjectId;
		Ev.ObjectName = Rec.TargetObjectName;
		Ev.ClassName = ResolvedClass;
		Ev.PropertyOrFunction = FunctionName;
		Ev.DurationMs = DurationMs;
		Ev.CurrentValue = FString::Printf(TEXT("%.3f ms"), DurationMs);
		Ev.Message = Rec.bIsSlow ? TEXT("Slow monitored function call") : InputsSummary;
		Ev.Category = TEXT("Function");
		PushTimelineEvent(MoveTemp(Ev));
	}
}

void UQuickWatchSubsystem::ClearFunctionHistory()
{
	FunctionCallHistory.Reset();
	for (TPair<FName, FQuickWatchFunctionMonitorEntry>& Pair : FunctionMonitors)
	{
		Pair.Value.InvocationCount = 0;
		Pair.Value.LastDurationMs = 0.0;
		Pair.Value.TotalDurationMs = 0.0;
		Pair.Value.MaxDurationMs = 0.0;
	}
}

void UQuickWatchSubsystem::RecordRpcEventInternal(UObject* TargetObject, const FString& RpcName, const FString& Direction, const FString& ParamsSummary)
{
	const double Now = FPlatformTime::Seconds();
	UWorld* World = GetWorld();

	FQuickWatchRpcRecord Rec;
	Rec.RecordId = NextRpcRecordId++;
	Rec.TimestampSeconds = Now;
	Rec.WorldLabel = World ? QuickWatchNetwork::NetModeToLabel(World->GetNetMode()) : TEXT("UNKNOWN");
	Rec.ActorName = IsValid(TargetObject) ? TargetObject->GetName() : TEXT("<None>");
	Rec.ClassName = IsValid(TargetObject) ? TargetObject->GetClass()->GetName() : TEXT("<None>");
	Rec.RpcName = RpcName;
	Rec.Direction = Direction;
	Rec.ParamsSummary = ParamsSummary;

	if (RpcHistory.Num() >= 1000)
	{
		RpcHistory.RemoveAt(0, 1, EAllowShrinking::No);
	}
	RpcHistory.Add(Rec);

	if (!bTimelinePaused)
	{
		FQuickWatchTimelineEvent Ev;
		Ev.EventType = EQuickWatchTimelineEventType::RpcEvent;
		Ev.SourceKind = EQuickWatchEventSource::Instrumented;
		Ev.ObjectId = IsValid(TargetObject) ? TargetObject->GetUniqueID() : 0;
		Ev.ObjectName = Rec.ActorName;
		Ev.ClassName = Rec.ClassName;
		Ev.PropertyOrFunction = RpcName;
		Ev.CurrentValue = Direction;
		Ev.Message = ParamsSummary;
		Ev.Category = TEXT("Network");
		PushTimelineEvent(MoveTemp(Ev));
	}
}

uint32 UQuickWatchSubsystem::CaptureAndStoreSnapshot(UObject* Target, const FString& SnapshotName, bool bIncludeEngineProps)
{
	FQuickWatchObjectSnapshot Snap = QuickWatchReflection::CaptureObjectSnapshot(Target, SnapshotName, bIncludeEngineProps, GetNumericPrecision());
	Snap.SnapshotId = NextSnapshotId++;
	if (IsValid(Target))
	{
		TrackObservedObject(Target);
	}
	StoredSnapshots.Add(MoveTemp(Snap));
	return StoredSnapshots.Last().SnapshotId;
}

const FQuickWatchObjectSnapshot* UQuickWatchSubsystem::FindSnapshot(uint32 SnapshotId) const
{
	for (const FQuickWatchObjectSnapshot& Snap : StoredSnapshots)
	{
		if (Snap.SnapshotId == SnapshotId)
		{
			return &Snap;
		}
	}
	return nullptr;
}

void UQuickWatchSubsystem::RemoveSnapshot(uint32 SnapshotId)
{
	StoredSnapshots.RemoveAll([SnapshotId](const FQuickWatchObjectSnapshot& S) { return S.SnapshotId == SnapshotId; });
}

void UQuickWatchSubsystem::StartRecordingInternal(const FString& SessionName)
{
	bIsRecording = true;
	bRecordingPaused = false;
	bTimelinePaused = false;
	CurrentSessionId = FGuid::NewGuid().ToString(EGuidFormats::Short);
	CurrentSessionName = SessionName.IsEmpty()
		? FString::Printf(TEXT("Session_%s"), *FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S")))
		: SessionName;
	SessionStartIso = FDateTime::UtcNow().ToIso8601();
	SessionStartTimeSeconds = FPlatformTime::Seconds();
	AccumulatedRecordingSeconds = 0.0;
	LastRecordingTickTime = SessionStartTimeSeconds;

	FQuickWatchTimelineEvent Ev;
	Ev.EventType = EQuickWatchTimelineEventType::DeveloperEvent;
	Ev.SourceKind = EQuickWatchEventSource::Instrumented;
	Ev.PropertyOrFunction = TEXT("Session");
	Ev.Message = FString::Printf(TEXT("Started recording session '%s'"), *CurrentSessionName);
	Ev.Category = TEXT("Session");
	PushTimelineEvent(MoveTemp(Ev));
}

void UQuickWatchSubsystem::StopRecordingInternal()
{
	if (!bIsRecording) return;
	bIsRecording = false;
	bRecordingPaused = false;
	LastRecordingTickTime = 0.0;

	FQuickWatchTimelineEvent Ev;
	Ev.EventType = EQuickWatchTimelineEventType::DeveloperEvent;
	Ev.SourceKind = EQuickWatchEventSource::Instrumented;
	Ev.PropertyOrFunction = TEXT("Session");
	Ev.Message = FString::Printf(TEXT("Stopped recording session '%s' (%.2fs)"), *CurrentSessionName, AccumulatedRecordingSeconds);
	Ev.Category = TEXT("Session");
	PushTimelineEvent(MoveTemp(Ev));
}

void UQuickWatchSubsystem::PauseRecordingInternal(bool bPause)
{
	if (!bIsRecording) return;
	bRecordingPaused = bPause;
	bTimelinePaused = bPause;
	LastRecordingTickTime = bPause ? 0.0 : FPlatformTime::Seconds();
}

FQuickWatchSessionData UQuickWatchSubsystem::BuildCurrentSessionData() const
{
	FQuickWatchSessionData Data;
	Data.Metadata.SchemaVersion = TEXT("2.0");
	Data.Metadata.SessionId = CurrentSessionId.IsEmpty() ? FGuid::NewGuid().ToString(EGuidFormats::Short) : CurrentSessionId;
	Data.Metadata.SessionName = CurrentSessionName.IsEmpty() ? TEXT("AdHoc_Session") : CurrentSessionName;
	Data.Metadata.EngineVersion = FEngineVersion::Current().ToString();
	Data.Metadata.ProjectName = FApp::GetProjectName();
	Data.Metadata.WorldName = GetWorld() ? GetWorld()->GetMapName() : TEXT("<None>");
	Data.Metadata.StartTimeIso = SessionStartIso.IsEmpty() ? FDateTime::UtcNow().ToIso8601() : SessionStartIso;
	Data.Metadata.DurationSeconds = AccumulatedRecordingSeconds;
	Data.Metadata.TotalEventsCaptured = static_cast<int32>(PerfStats.TotalEventsCaptured);
	Data.Metadata.TotalEventsDropped = static_cast<int32>(PerfStats.TotalEventsDropped);

	ObservedObjectsMap.GenerateValueArray(Data.ObservedObjects);
	Data.TimelineEvents = TimelineEvents;
	FunctionMonitors.GenerateValueArray(Data.FunctionSummaries);
	Data.FunctionCalls = FunctionCallHistory;
	Data.Snapshots = StoredSnapshots;
	return Data;
}

bool UQuickWatchSubsystem::ExportCurrentSessionToFile(const FString& FilePath) const
{
	return QuickWatchSession::ExportSessionToFile(BuildCurrentSessionData(), FilePath);
}

bool UQuickWatchSubsystem::ExportCurrentReportToFile(const FString& FilePath) const
{
	return QuickWatchSession::ExportMarkdownReportToFile(BuildCurrentSessionData(), FilePath);
}

void UQuickWatchSubsystem::ApplySettings(const FQuickWatchSettings& NewSettings, bool bSaveToDisk)
{
	Settings = NewSettings;
	Settings.SamplingHz = FMath::Clamp(Settings.SamplingHz, 1.0f, 60.0f);
	Settings.NumericPrecision = FMath::Clamp(Settings.NumericPrecision, 0, 6);
	Settings.MaxTimelineEvents = FMath::Clamp(Settings.MaxTimelineEvents, 100, 50000);
	Settings.MaxFunctionCallHistory = FMath::Clamp(Settings.MaxFunctionCallHistory, 100, 20000);
	Settings.MaxGraphSamples = FMath::Clamp(Settings.MaxGraphSamples, 60, 5000);
	SampleIntervalSeconds = 1.0 / static_cast<double>(Settings.SamplingHz);
	bVisible = Settings.OverlayConfig.bOverlayEnabled;

	if (bSaveToDisk)
	{
		QuickWatchSession::SaveSettings(Settings);
	}
	++WatchRevision;
}

void UQuickWatchSubsystem::ResetSettingsToDefaults(bool bSaveToDisk)
{
	ApplySettings(FQuickWatchSettings(), bSaveToDisk);
}

void UQuickWatchSubsystem::SetKeyBindChord(EQuickWatchKeyBindTarget Target, const FQuickWatchKeyChord& Chord, bool bSaveToDisk)
{
	switch (Target)
	{
	case EQuickWatchKeyBindTarget::ToggleMenu:     Settings.ToggleMenuKey = Chord; break;
	case EQuickWatchKeyBindTarget::ToggleCallouts: Settings.ToggleCalloutsKey = Chord; break;
	case EQuickWatchKeyBindTarget::CycleFocus:     Settings.CycleFocusKey = Chord; break;
	default: return;
	}

	if (bSaveToDisk)
	{
		QuickWatchSession::SaveSettings(Settings);
	}
}

TSharedPtr<SWidget> UQuickWatchSubsystem::GetOrCreateDebugSuiteContent()
{
#if !UE_BUILD_SHIPPING
	if (bIsDeinitializing)
	{
		return nullptr;
	}
	EnsureOverlayCreated();
	if (OverlayWidget.IsValid())
	{
		return OverlayWidget->GetOrCreateDebugSuiteContent();
	}
#endif
	return nullptr;
}

TSharedPtr<SWidget> UQuickWatchSubsystem::GetOverlayLifetimeHandle() const
{
#if !UE_BUILD_SHIPPING
	return OverlayWidget;
#else
	return nullptr;
#endif
}

void UQuickWatchSubsystem::NotifyEditorTabVisibilityChanged(bool bIsOpen)
{
#if !UE_BUILD_SHIPPING
	bMenuOpen = bIsOpen;
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->NotifyMenuStateChanged();
	}
#endif
}

void UQuickWatchSubsystem::UpdatePerfMemoryEstimate()
{
	uint64 Bytes = 0;
	Bytes += static_cast<uint64>(WatchedProperties.GetAllocatedSize());
	for (const FWatchedPropertyEntry& E : WatchedProperties)
	{
		Bytes += static_cast<uint64>(E.GraphSeries.Samples.GetAllocatedSize());
	}
	Bytes += static_cast<uint64>(CustomGetters.GetAllocatedSize());
	Bytes += static_cast<uint64>(ManualValues.GetAllocatedSize());
	Bytes += static_cast<uint64>(TimelineEvents.GetAllocatedSize()) + static_cast<uint64>(TimelineEvents.Num()) * 160ULL;
	Bytes += static_cast<uint64>(FunctionCallHistory.GetAllocatedSize()) + static_cast<uint64>(FunctionCallHistory.Num()) * 128ULL;
	Bytes += static_cast<uint64>(RpcHistory.GetAllocatedSize());
	Bytes += static_cast<uint64>(StoredSnapshots.GetAllocatedSize()) + static_cast<uint64>(StoredSnapshots.Num()) * 1024ULL;
	PerfStats.EstimatedMemoryBytes = Bytes;
}

void UQuickWatchSubsystem::EnsureOverlayCreated()
{
#if !UE_BUILD_SHIPPING
	if (OverlayWidget.IsValid()) return;

	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport) return;

	OverlayWidget = SNew(SQuickWatchOverlay).Subsystem(this);
	Viewport->AddViewportWidgetContent(OverlayWidget.ToSharedRef(), 100);
#endif
}

void UQuickWatchSubsystem::RegisterActorSpawnedHandler()
{
#if !UE_BUILD_SHIPPING
	if (UWorld* World = GetWorld())
	{
		if (!ActorSpawnedHandle.IsValid())
		{
			ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
				FOnActorSpawned::FDelegate::CreateUObject(this, &UQuickWatchSubsystem::OnActorSpawned)
			);
		}
	}
#endif
}

void UQuickWatchSubsystem::OnActorSpawned(AActor* SpawnedActor)
{
	if (!IsValid(SpawnedActor))
	{
		return;
	}

	if (bIsRecording && !bRecordingPaused && Settings.bRecordLifecycleEvents)
	{
		FQuickWatchTimelineEvent Ev;
		Ev.EventType = EQuickWatchTimelineEventType::ObjectLifecycle;
		Ev.SourceKind = EQuickWatchEventSource::Instrumented;
		Ev.ObjectId = SpawnedActor->GetUniqueID();
		Ev.ObjectName = SpawnedActor->GetName();
		Ev.ClassName = SpawnedActor->GetClass()->GetName();
		Ev.PropertyOrFunction = TEXT("Spawned");
		Ev.Message = TEXT("Actor dynamically spawned");
		Ev.Category = TEXT("Lifecycle");
		PushTimelineEvent(MoveTemp(Ev));
	}

	if (ClassCalloutRules.Num() == 0)
	{
		return;
	}

	for (const FQuickWatchClassCalloutRule& Rule : ClassCalloutRules)
	{
		if (UClass* TargetCls = Rule.TargetClass.Get())
		{
			if (SpawnedActor->IsA(TargetCls))
			{
				TrackCalloutActor(SpawnedActor);
				return;
			}
		}
	}
}

void UQuickWatchSubsystem::TrackCalloutActor(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return;
	}

	for (const TWeakObjectPtr<AActor>& Existing : CachedCalloutActors)
	{
		if (Existing.Get() == Actor)
		{
			return;
		}
	}

	CachedCalloutActors.Add(Actor);
	if (!FocusedCalloutActor.IsValid())
	{
		FocusedCalloutActor = Actor;
	}
}

void UQuickWatchSubsystem::RebuildCalloutActorCache()
{
	CachedCalloutActors.Reset();
	TSet<AActor*> Seen;

	auto AddUnique = [&](AActor* Act)
	{
		if (IsValid(Act) && !Seen.Contains(Act))
		{
			Seen.Add(Act);
			CachedCalloutActors.Add(Act);
		}
	};

	for (const FQuickWatchActorCalloutRule& R : ActorCalloutRules)
	{
		AddUnique(R.TargetActor.Get());
	}

	if (ClassCalloutRules.Num() > 0)
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Act = *It;
				if (!IsValid(Act)) continue;
				for (const FQuickWatchClassCalloutRule& R : ClassCalloutRules)
				{
					if (UClass* Cls = R.TargetClass.Get())
					{
						if (Act->IsA(Cls))
						{
							AddUnique(Act);
							break;
						}
					}
				}
			}
		}
	}

	for (const auto& Pair : ActorCalloutValues)
	{
		AddUnique(Cast<AActor>(Pair.Key.ResolveObjectPtr()));
	}

	for (const auto& Pair : ActorCalloutProblems)
	{
		AddUnique(Cast<AActor>(Pair.Key.ResolveObjectPtr()));
	}

	if (!FocusedCalloutActor.IsValid() && CachedCalloutActors.Num() > 0)
	{
		FocusedCalloutActor = CachedCalloutActors[0];
	}
}

void UQuickWatchSubsystem::TryAutoLoadPreset()
{
	UWorld* World = GetWorld();
	if (!World) return;

	++AutoLoadAttempts;
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	if (Pawn || AutoLoadAttempts >= 15)
	{
		World->GetTimerManager().ClearTimer(AutoLoadTimerHandle);
		if (!PresetStore.AutoLoadPreset.IsEmpty())
		{
			LoadPreset(PresetStore.AutoLoadPreset);
		}
	}
}

UQuickWatchSubsystem* UQuickWatchSubsystem::Get(UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine) return nullptr;
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UQuickWatchSubsystem>() : nullptr;
}

// ============================================================================
// Blueprint Static API - HUD, Menu, Callouts & v2.0 Tracing
// ============================================================================

void UQuickWatchSubsystem::WatchProperty(UObject* WorldContextObject, UObject* Target, FName PropertyName, FString Label, FString Category)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->AddPropertyWatchInternal(Target, PropertyName, Label, Category);
	}
}

void UQuickWatchSubsystem::UnwatchProperty(UObject* WorldContextObject, UObject* Target, FName PropertyName)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->RemovePropertyWatchInternal(Target, PropertyName);
	}
}

void UQuickWatchSubsystem::WatchAllProperties(UObject* WorldContextObject, UObject* Target)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->AddAllPropertiesInternal(Target);
	}
}

void UQuickWatchSubsystem::WatchValue(UObject* WorldContextObject, FName Key, const FString& Value, FLinearColor Color, FString Category)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->SetManualValueInternal(Key, Value, Color, Category);
	}
}

void UQuickWatchSubsystem::RegisterBlueprintAction(UObject* WorldContextObject, UObject* Owner, FName ActionName, FString Category, FQuickWatchActionDelegate OnExecute)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->RegisterCustomAction(Owner, ActionName, ActionName.ToString(), Category.IsEmpty() ? TEXT("Blueprint") : Category, [OnExecute]()
		{
			OnExecute.ExecuteIfBound();
		});
	}
}

void UQuickWatchSubsystem::ClearWatches(UObject* WorldContextObject)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->ClearAllInternal();
	}
}

void UQuickWatchSubsystem::SetOverlayVisible(UObject* WorldContextObject, bool bInVisible)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->bVisible = bInVisible;
		Sub->Settings.OverlayConfig.bOverlayEnabled = bInVisible;
	}
}

void UQuickWatchSubsystem::ToggleDebugMenu(UObject* WorldContextObject)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->ToggleMenuInternal();
	}
}

bool UQuickWatchSubsystem::LoadPresetByName(UObject* WorldContextObject, const FString& PresetName)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		return Sub->LoadPreset(PresetName);
	}
	return false;
}

void UQuickWatchSubsystem::WatchActorCallout(UObject* WorldContextObject, AActor* TargetActor, FName PropertyPath, FString Label)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->AddActorCalloutInternal(TargetActor, PropertyPath, Label);
	}
}

void UQuickWatchSubsystem::WatchClassCallout(UObject* WorldContextObject, UClass* TargetClass, FName PropertyPath, FString Label)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->AddClassCalloutInternal(TargetClass, PropertyPath, Label);
	}
}

void UQuickWatchSubsystem::SetActorCalloutValue(UObject* WorldContextObject, AActor* TargetActor, FName Key, const FString& Value)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->SetActorCalloutValueInternal(TargetActor, Key, Value);
	}
}

void UQuickWatchSubsystem::ReportActorProblem(UObject* WorldContextObject, AActor* TargetActor, FName Key, const FString& Message)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->ReportActorProblemInternal(TargetActor, Key, Message);
	}
}

void UQuickWatchSubsystem::ClearActorProblem(UObject* WorldContextObject, AActor* TargetActor, FName Key)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->ClearActorProblemInternal(TargetActor, Key);
	}
}

void UQuickWatchSubsystem::SetWorldCalloutsEnabled(UObject* WorldContextObject, bool bEnabled)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->bWorldCalloutsEnabled = bEnabled;
	}
}

void UQuickWatchSubsystem::RecordDeveloperEvent(UObject* WorldContextObject, const FString& Category, const FString& Message)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		FQuickWatchTimelineEvent Ev;
		Ev.EventType = EQuickWatchTimelineEventType::DeveloperEvent;
		Ev.SourceKind = EQuickWatchEventSource::Instrumented;
		Ev.ObjectId = IsValid(WorldContextObject) ? WorldContextObject->GetUniqueID() : 0;
		Ev.ObjectName = IsValid(WorldContextObject) ? WorldContextObject->GetName() : TEXT("<World>");
		Ev.Category = Category.IsEmpty() ? TEXT("Developer") : Category;
		Ev.Message = Message;
		Sub->PushTimelineEvent(MoveTemp(Ev));
	}
}

void UQuickWatchSubsystem::RecordFunctionExecution(UObject* TargetObject, const FString& FunctionName, float DurationMs, const FString& InputsSummary, const FString& ReturnSummary)
{
	if (UQuickWatchSubsystem* Sub = Get(TargetObject))
	{
		const FString ClsName = IsValid(TargetObject) ? TargetObject->GetClass()->GetName() : TEXT("Blueprint");
		Sub->RecordFunctionCallInternal(TargetObject, ClsName, FunctionName, static_cast<double>(DurationMs), InputsSummary, FString(), ReturnSummary);
	}
}

void UQuickWatchSubsystem::RecordRpcEvent(UObject* TargetObject, const FString& RpcName, const FString& Direction, const FString& ParamsSummary)
{
	if (UQuickWatchSubsystem* Sub = Get(TargetObject))
	{
		Sub->RecordRpcEventInternal(TargetObject, RpcName, Direction, ParamsSummary);
	}
}

void UQuickWatchSubsystem::AddTimelineBookmark(UObject* WorldContextObject, const FString& Label)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->AddBookmarkInternal(Label);
	}
}

void UQuickWatchSubsystem::StartSessionRecording(UObject* WorldContextObject, const FString& SessionName)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->StartRecordingInternal(SessionName);
	}
}

void UQuickWatchSubsystem::StopSessionRecording(UObject* WorldContextObject)
{
	if (UQuickWatchSubsystem* Sub = Get(WorldContextObject))
	{
		Sub->StopRecordingInternal();
	}
}

// ============================================================================
// Custom C++ Getters & Actions
// ============================================================================

void UQuickWatchSubsystem::RegisterCustomGetter(UObject* Owner, FName Key, const FString& Label, const FString& Category, TFunction<FString()> Getter)
{
	if (Key.IsNone() || !Getter) return;
	EnsureOverlayCreated();

	for (FWatchedCustomGetterEntry& Existing : CustomGetters)
	{
		if (Existing.Key == Key)
		{
			Existing.Owner = Owner;
			Existing.DisplayLabel = Label.IsEmpty() ? Key.ToString() : Label;
			Existing.Category = Category.IsEmpty() ? TEXT("Custom") : Category;
			Existing.Getter = MoveTemp(Getter);
			Existing.NextSampleTime = 0.0;
			++WatchRevision;
			return;
		}
	}

	FWatchedCustomGetterEntry Entry;
	Entry.Owner = Owner;
	Entry.Key = Key;
	Entry.DisplayLabel = Label.IsEmpty() ? Key.ToString() : Label;
	Entry.Category = Category.IsEmpty() ? TEXT("Custom") : Category;
	Entry.Getter = MoveTemp(Getter);
	CustomGetters.Add(MoveTemp(Entry));
	++WatchRevision;
}

void UQuickWatchSubsystem::UnregisterCustomGetter(FName Key)
{
	if (CustomGetters.RemoveAll([Key](const FWatchedCustomGetterEntry& E) { return E.Key == Key; }) > 0)
	{
		++WatchRevision;
	}
}

void UQuickWatchSubsystem::RegisterCustomAction(UObject* Owner, FName Key, const FString& Label, const FString& Category, TFunction<void()> Callback)
{
	if (Key.IsNone() || !Callback) return;
	EnsureOverlayCreated();

	for (FQuickWatchActionEntry& Existing : RegisteredActions)
	{
		if (Existing.Key == Key)
		{
			Existing.Owner = Owner;
			Existing.DisplayLabel = Label.IsEmpty() ? Key.ToString() : Label;
			Existing.Category = Category.IsEmpty() ? TEXT("General") : Category;
			Existing.Callback = MoveTemp(Callback);
			++ActionRevision;
			return;
		}
	}

	FQuickWatchActionEntry Entry;
	Entry.Owner = Owner;
	Entry.Key = Key;
	Entry.DisplayLabel = Label.IsEmpty() ? Key.ToString() : Label;
	Entry.Category = Category.IsEmpty() ? TEXT("General") : Category;
	Entry.Callback = MoveTemp(Callback);
	RegisteredActions.Add(MoveTemp(Entry));
	++ActionRevision;
}

void UQuickWatchSubsystem::UnregisterCustomAction(FName Key)
{
	if (RegisteredActions.RemoveAll([Key](const FQuickWatchActionEntry& E) { return E.Key == Key; }) > 0)
	{
		++ActionRevision;
	}
}

void UQuickWatchSubsystem::PruneInvalidEntriesIfNeeded(double CurrentTime)
{
	if (CurrentTime < NextPruneTime)
	{
		return;
	}
	NextPruneTime = CurrentTime + 1.0;

	const int32 RemovedGetters = CustomGetters.RemoveAll([](const FWatchedCustomGetterEntry& E)
	{
		return E.Owner.IsExplicitlyNull() ? false : !E.Owner.IsValid();
	});
	if (RemovedGetters > 0) ++WatchRevision;

	const int32 RemovedActions = RegisteredActions.RemoveAll([](const FQuickWatchActionEntry& E)
	{
		return E.Owner.IsExplicitlyNull() ? false : !E.Owner.IsValid();
	});
	if (RemovedActions > 0) ++ActionRevision;

	ActorCalloutRules.RemoveAll([](const FQuickWatchActorCalloutRule& R) { return !R.TargetActor.IsValid(); });
	ClassCalloutRules.RemoveAll([](const FQuickWatchClassCalloutRule& R) { return !R.TargetClass.IsValid(); });
	CachedCalloutActors.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });

	for (auto It = ActorCalloutValues.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Key().ResolveObjectPtr())) It.RemoveCurrent();
	}
	for (auto It = ActorCalloutProblems.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Key().ResolveObjectPtr())) It.RemoveCurrent();
	}
	for (auto It = CalloutRuntimeStates.CreateIterator(); It; ++It)
	{
		if (!IsValid(It.Key().ResolveObjectPtr())) It.RemoveCurrent();
	}

	UpdatePerfMemoryEstimate();
}

// ============================================================================
// HUD Watch Management
// ============================================================================

void UQuickWatchSubsystem::AddPropertyWatchInternal(UObject* Target, FName PropertyName, const FString& Label, const FString& Category, const FString& OverlayGroup)
{
	if (!IsValid(Target) || PropertyName.IsNone()) return;
	EnsureOverlayCreated();

	if (IsPropertyWatched(Target, PropertyName)) return;

	TrackObservedObject(Target);

	FWatchedPropertyEntry Entry;
	Entry.TargetObject = Target;
	Entry.PropertyName = PropertyName;
	QuickWatchReflection::ParsePathSegments(PropertyName, Entry.PathSegments);
	Entry.DisplayLabel = Label.IsEmpty() ? QuickWatchReflection::MakeShortDisplayLabel(PropertyName.ToString()) : Label;
	Entry.Category = Category.IsEmpty() ? TEXT("General") : Category;
	Entry.OverlayGroup = OverlayGroup.IsEmpty() ? TEXT("Default") : OverlayGroup;
	Entry.CachedObjectName = Target->GetName();
	Entry.CachedClassName = Target->GetClass() ? Target->GetClass()->GetName() : TEXT("");
	Entry.TargetUniqueId = Target->GetUniqueID();
	Entry.GraphSeries.MaxSamples = Settings.MaxGraphSamples;

	WatchedProperties.Add(MoveTemp(Entry));
	++WatchRevision;
}

void UQuickWatchSubsystem::RemovePropertyWatchInternal(UObject* Target, FName PropertyName)
{
	const int32 Removed = WatchedProperties.RemoveAll([Target, PropertyName](const FWatchedPropertyEntry& E)
	{
		return E.TargetObject.Get() == Target && E.PropertyName == PropertyName;
	});
	if (Removed > 0) ++WatchRevision;
}

void UQuickWatchSubsystem::RemoveManualValueInternal(FName Key)
{
	if (ManualValues.Remove(Key) > 0) ++WatchRevision;
}

bool UQuickWatchSubsystem::IsPropertyWatched(UObject* Target, FName PropertyName) const
{
	for (const FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		if (Entry.TargetObject.Get() == Target && Entry.PropertyName == PropertyName)
		{
			return true;
		}
	}
	return false;
}

void UQuickWatchSubsystem::PruneDestroyedWatches()
{
	const int32 Removed = WatchedProperties.RemoveAll([](const FWatchedPropertyEntry& E)
	{
		return !E.TargetObject.IsValid();
	});
	if (Removed > 0) ++WatchRevision;
}

void UQuickWatchSubsystem::SetPropertyGraphEnabled(UObject* Target, FName PropertyName, bool bEnabled)
{
	for (FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		if (Entry.TargetObject.Get() == Target && Entry.PropertyName == PropertyName)
		{
			Entry.bGraphEnabled = bEnabled;
			if (!bEnabled) Entry.GraphSeries.Reset();
			return;
		}
	}
}

void UQuickWatchSubsystem::ResetPropertyGraph(UObject* Target, FName PropertyName)
{
	for (FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		if (Entry.TargetObject.Get() == Target && Entry.PropertyName == PropertyName)
		{
			Entry.GraphSeries.Reset();
			return;
		}
	}
}

void UQuickWatchSubsystem::SetPropertyGraphPaused(UObject* Target, FName PropertyName, bool bPaused)
{
	for (FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		if (Entry.TargetObject.Get() == Target && Entry.PropertyName == PropertyName)
		{
			Entry.GraphSeries.bPaused = bPaused;
			return;
		}
	}
}

void UQuickWatchSubsystem::AddAllPropertiesInternal(UObject* Target)
{
	if (!IsValid(Target)) return;
	EnsureOverlayCreated();

	if (Cast<AActor>(Target))
	{
		AddPropertyWatchInternal(Target, FName(TEXT("Speed")), TEXT("Speed"), TEXT("Movement"));
	}

	constexpr int32 MaxAutoProperties = 25;
	int32 AddedCount = 0;

	for (UClass* Cls = Target->GetClass(); Cls && AddedCount < MaxAutoProperties; Cls = Cls->GetSuperClass())
	{
		if (QuickWatchReflection::IsEngineBasePackage(Cls)) break;

		for (TFieldIterator<FProperty> It(Cls, EFieldIteratorFlags::ExcludeSuper); It && AddedCount < MaxAutoProperties; ++It)
		{
			const FProperty* Prop = *It;
			if (QuickWatchReflection::ShouldSkipInternalProperty(Prop)) continue;

			const int32 PrevNum = WatchedProperties.Num();
			FString Cat = QuickWatchReflection::GetPropertyCategory(Prop);
			AddPropertyWatchInternal(Target, Prop->GetFName(), Prop->GetName(), Cat.IsEmpty() ? TEXT("General") : Cat);
			if (WatchedProperties.Num() > PrevNum) ++AddedCount;
		}
	}
}

void UQuickWatchSubsystem::SetManualValueInternal(FName Key, const FString& Value, FLinearColor Color, const FString& Category)
{
	EnsureOverlayCreated();

	if (FWatchedManualEntry* Existing = ManualValues.Find(Key))
	{
		if (Existing->Value != Value)
		{
			Existing->PreviousValue = Existing->Value;
			Existing->Value = Value;
			Existing->CachedDisplayText = FText::FromString(Value);
			Existing->LastChangedTime = FPlatformTime::Seconds();
			++Existing->ChangeCount;

			if (!bTimelinePaused)
			{
				FQuickWatchTimelineEvent Ev;
				Ev.EventType = EQuickWatchTimelineEventType::VariableChange;
				Ev.SourceKind = EQuickWatchEventSource::Instrumented;
				Ev.ObjectName = TEXT("Manual");
				Ev.PropertyOrFunction = Key.ToString();
				Ev.PreviousValue = Existing->PreviousValue;
				Ev.CurrentValue = Value;
				Ev.Category = Existing->Category;
				PushTimelineEvent(MoveTemp(Ev));
			}
		}
		Existing->Color = Color;
		if (!Category.IsEmpty()) Existing->Category = Category;
	}
	else
	{
		FWatchedManualEntry NewEntry;
		NewEntry.Value = Value;
		NewEntry.CachedDisplayText = FText::FromString(Value);
		NewEntry.Category = Category.IsEmpty() ? TEXT("Values") : Category;
		NewEntry.Color = Color;
		NewEntry.LastChangedTime = -10.0;
		ManualValues.Add(Key, MoveTemp(NewEntry));
		++WatchRevision;
	}
}

void UQuickWatchSubsystem::ClearAllInternal()
{
	WatchedProperties.Empty();
	ManualValues.Empty();
	ClearWorldCalloutsInternal();
	++WatchRevision;
}

void UQuickWatchSubsystem::ResetAllStatsInternal()
{
	for (auto& E : WatchedProperties)
	{
		E.Stats.Reset();
		E.GraphSeries.Reset();
		E.NextSampleTime = 0.0;
	}
	for (auto& G : CustomGetters)
	{
		G.Stats.Reset();
		G.GraphSeries.Reset();
		G.NextSampleTime = 0.0;
	}
	for (auto& M : ManualValues)
	{
		M.Value.Stats.Reset();
	}
	PerfStats.Reset();
}

void UQuickWatchSubsystem::SetMenuOpenInternal(bool bOpen)
{
#if !UE_BUILD_SHIPPING
	if (bMenuOpen == bOpen) return;

	EnsureOverlayCreated();
	bMenuOpen = bOpen;

#if WITH_EDITOR
	if (bMenuOpen)
	{
		FQuickWatchModule::OpenQuickWatchTab();
	}
	else
	{
		FQuickWatchModule::CloseQuickWatchTab();
	}
#endif

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (bMenuOpen)
			{
				bPrevShowMouseCursor = PC->bShowMouseCursor;
				PC->SetShowMouseCursor(true);

				FInputModeGameAndUI InputMode;
				InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				InputMode.SetHideCursorDuringCapture(false);
				PC->SetInputMode(InputMode);
			}
			else
			{
				PC->SetShowMouseCursor(bPrevShowMouseCursor);
				if (!bPrevShowMouseCursor)
				{
					FInputModeGameOnly InputMode;
					PC->SetInputMode(InputMode);
				}
			}
		}
	}

	if (OverlayWidget.IsValid())
	{
		OverlayWidget->NotifyMenuStateChanged();
	}
#endif
}

// ============================================================================
// World-Space Callout Management (Preserved from v1.0)
// ============================================================================

void UQuickWatchSubsystem::AddActorCalloutInternal(AActor* TargetActor, FName PropertyPath, const FString& Label)
{
	if (!IsValid(TargetActor) || PropertyPath.IsNone()) return;
	EnsureOverlayCreated();

	if (IsActorCalloutWatched(TargetActor, PropertyPath)) return;

	FQuickWatchActorCalloutRule Rule;
	Rule.TargetActor = TargetActor;
	Rule.PropertyPath = PropertyPath;
	QuickWatchReflection::ParsePathSegments(PropertyPath, Rule.PathSegments);
	Rule.DisplayLabel = Label.IsEmpty() ? QuickWatchReflection::MakeShortDisplayLabel(PropertyPath.ToString()) : Label;
	ActorCalloutRules.Add(MoveTemp(Rule));

	TrackCalloutActor(TargetActor);
}

void UQuickWatchSubsystem::RemoveActorCalloutInternal(AActor* TargetActor, FName PropertyPath)
{
	const int32 Removed = ActorCalloutRules.RemoveAll([TargetActor, PropertyPath](const FQuickWatchActorCalloutRule& R)
	{
		return R.TargetActor.Get() == TargetActor && R.PropertyPath == PropertyPath;
	});
	if (Removed > 0) RebuildCalloutActorCache();
}

bool UQuickWatchSubsystem::IsActorCalloutWatched(AActor* TargetActor, FName PropertyPath) const
{
	for (const FQuickWatchActorCalloutRule& R : ActorCalloutRules)
	{
		if (R.TargetActor.Get() == TargetActor && R.PropertyPath == PropertyPath) return true;
	}
	return false;
}

void UQuickWatchSubsystem::AddClassCalloutInternal(UClass* TargetClass, FName PropertyPath, const FString& Label)
{
	if (!IsValid(TargetClass) || PropertyPath.IsNone()) return;
	EnsureOverlayCreated();

	if (IsClassCalloutWatched(TargetClass, PropertyPath)) return;

	FQuickWatchClassCalloutRule Rule;
	Rule.TargetClass = TargetClass;
	Rule.PropertyPath = PropertyPath;
	QuickWatchReflection::ParsePathSegments(PropertyPath, Rule.PathSegments);
	Rule.DisplayLabel = Label.IsEmpty() ? QuickWatchReflection::MakeShortDisplayLabel(PropertyPath.ToString()) : Label;
	ClassCalloutRules.Add(MoveTemp(Rule));

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AActor> It(World, TargetClass); It; ++It)
		{
			TrackCalloutActor(*It);
		}
	}
}

void UQuickWatchSubsystem::RemoveClassCalloutInternal(UClass* TargetClass, FName PropertyPath)
{
	const int32 Removed = ClassCalloutRules.RemoveAll([TargetClass, PropertyPath](const FQuickWatchClassCalloutRule& R)
	{
		return R.TargetClass.Get() == TargetClass && R.PropertyPath == PropertyPath;
	});
	if (Removed > 0) RebuildCalloutActorCache();
}

bool UQuickWatchSubsystem::IsClassCalloutWatched(UClass* TargetClass, FName PropertyPath) const
{
	for (const FQuickWatchClassCalloutRule& R : ClassCalloutRules)
	{
		if (R.TargetClass.Get() == TargetClass && R.PropertyPath == PropertyPath) return true;
	}
	return false;
}

void UQuickWatchSubsystem::SetActorCalloutValueInternal(AActor* TargetActor, FName Key, const FString& Value)
{
	if (!IsValid(TargetActor) || Key.IsNone()) return;
	EnsureOverlayCreated();

	TMap<FName, FQuickWatchActorValue>& Map = ActorCalloutValues.FindOrAdd(FObjectKey(TargetActor));
	if (FQuickWatchActorValue* Existing = Map.Find(Key))
	{
		if (Existing->Value != Value)
		{
			Existing->Value = Value;
			Existing->LastChangedTime = FPlatformTime::Seconds();
		}
	}
	else
	{
		Map.Add(Key, { Value, FPlatformTime::Seconds() });
		TrackCalloutActor(TargetActor);
	}
}

void UQuickWatchSubsystem::ReportActorProblemInternal(AActor* TargetActor, FName Key, const FString& Message)
{
	if (!IsValid(TargetActor) || Key.IsNone()) return;
	EnsureOverlayCreated();

	TMap<FName, FQuickWatchActorProblem>& Map = ActorCalloutProblems.FindOrAdd(FObjectKey(TargetActor));
	Map.Add(Key, { Message, FPlatformTime::Seconds() });
	TrackCalloutActor(TargetActor);
}

void UQuickWatchSubsystem::ClearActorProblemInternal(AActor* TargetActor, FName Key)
{
	if (!IsValid(TargetActor)) return;
	if (TMap<FName, FQuickWatchActorProblem>* Map = ActorCalloutProblems.Find(FObjectKey(TargetActor)))
	{
		Map->Remove(Key);
		if (Map->Num() == 0)
		{
			ActorCalloutProblems.Remove(FObjectKey(TargetActor));
			RebuildCalloutActorCache();
		}
	}
}

void UQuickWatchSubsystem::ClearWorldCalloutsInternal()
{
	ActorCalloutRules.Empty();
	ClassCalloutRules.Empty();
	ActorCalloutValues.Empty();
	ActorCalloutProblems.Empty();
	CalloutRuntimeStates.Empty();
	CachedCalloutActors.Empty();
	FocusedCalloutActor.Reset();
}

void UQuickWatchSubsystem::SetFocusedCalloutActorInternal(AActor* Actor)
{
	FocusedCalloutActor = Actor;
}

void UQuickWatchSubsystem::CycleFocusedCalloutActorInternal()
{
	TArray<AActor*> LiveActors;
	LiveActors.Reserve(CachedCalloutActors.Num());

	for (const TWeakObjectPtr<AActor>& WeakAct : CachedCalloutActors)
	{
		if (AActor* Act = WeakAct.Get()) LiveActors.Add(Act);
	}

	if (LiveActors.Num() == 0)
	{
		FocusedCalloutActor.Reset();
		return;
	}

	LiveActors.Sort([](const AActor& A, const AActor& B)
	{
		return A.GetActorNameOrLabel() < B.GetActorNameOrLabel();
	});

	const int32 CurrentIdx = LiveActors.IndexOfByKey(FocusedCalloutActor.Get());
	const int32 NextIdx = (CurrentIdx == INDEX_NONE) ? 0 : ((CurrentIdx + 1) % LiveActors.Num());
	FocusedCalloutActor = LiveActors[NextIdx];
}

// ============================================================================
// Presets (HUD + 3D Callouts) & Snapshot Export
// ============================================================================

static UClass* ResolveClassByQuery(const FString& Query)
{
	if (Query.IsEmpty()) return nullptr;
	if (UClass* Found = FindObject<UClass>(nullptr, *Query)) return Found;
	if (Query.StartsWith(TEXT("/")))
	{
		if (UClass* Loaded = LoadObject<UClass>(nullptr, *Query)) return Loaded;
	}

	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Cls = *It;
		if (IsValid(Cls) && (Cls->GetName().Equals(Query, ESearchCase::IgnoreCase) ||
		                     Cls->GetPathName().Equals(Query, ESearchCase::IgnoreCase)))
		{
			return Cls;
		}
	}
	return nullptr;
}

bool UQuickWatchSubsystem::SaveCurrentPreset(const FString& PresetName)
{
	if (PresetName.IsEmpty()) return false;

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;

	FQuickWatchPresetData Data;

	for (const FWatchedPropertyEntry& Entry : WatchedProperties)
	{
		UObject* Target = Entry.TargetObject.Get();
		if (!IsValid(Target)) continue;

		FQuickWatchPresetItem Item;
		if (Target == PlayerPawn)
		{
			Item.TargetMode = TEXT("Player");
		}
		else
		{
			Item.TargetMode = TEXT("Actor");
			if (AActor* Act = Cast<AActor>(Target)) Item.ActorQuery = Act->GetClass()->GetName();
			else Item.ActorQuery = Target->GetName();
		}
		Item.PropertyPath = Entry.PropertyName.ToString();
		Item.Label = Entry.DisplayLabel;
		Item.Category = Entry.Category;
		Data.HudItems.Add(MoveTemp(Item));
	}

	for (const FQuickWatchClassCalloutRule& Rule : ClassCalloutRules)
	{
		UClass* Cls = Rule.TargetClass.Get();
		if (!IsValid(Cls)) continue;

		FQuickWatchPresetCalloutItem Item;
		Item.TargetMode = TEXT("Class");
		Item.TargetQuery = Cls->GetPathName();
		Item.PropertyPath = Rule.PropertyPath.ToString();
		Item.Label = Rule.DisplayLabel;
		Data.CalloutItems.Add(MoveTemp(Item));
	}

	for (const FQuickWatchActorCalloutRule& Rule : ActorCalloutRules)
	{
		AActor* Act = Rule.TargetActor.Get();
		if (!IsValid(Act)) continue;

		FQuickWatchPresetCalloutItem Item;
		Item.TargetMode = TEXT("Actor");
		Item.TargetQuery = Act->GetActorNameOrLabel();
		Item.PropertyPath = Rule.PropertyPath.ToString();
		Item.Label = Rule.DisplayLabel;
		Data.CalloutItems.Add(MoveTemp(Item));
	}

	if (Data.TotalCount() == 0) return false;

	PresetStore.Presets.Add(PresetName, MoveTemp(Data));
	return QuickWatchPresets::SaveStore(PresetStore);
}

bool UQuickWatchSubsystem::LoadPreset(const FString& PresetName)
{
	const FQuickWatchPresetData* Data = PresetStore.Presets.Find(PresetName);
	if (!Data) return false;

	UWorld* World = GetWorld();
	if (!World) return false;

	WatchedProperties.Empty();
	ActorCalloutRules.Empty();
	ClassCalloutRules.Empty();
	CachedCalloutActors.Empty();
	CalloutRuntimeStates.Empty();

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;

	for (const FQuickWatchPresetItem& Item : Data->HudItems)
	{
		UObject* ResolvedTarget = nullptr;
		if (Item.TargetMode.Equals(TEXT("Player"), ESearchCase::IgnoreCase))
		{
			ResolvedTarget = PlayerPawn;
		}
		else if (!Item.ActorQuery.IsEmpty())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (It->GetClass()->GetName().Contains(Item.ActorQuery, ESearchCase::IgnoreCase) ||
				    It->GetActorNameOrLabel().Contains(Item.ActorQuery, ESearchCase::IgnoreCase))
				{
					ResolvedTarget = *It;
					break;
				}
			}
		}

		if (IsValid(ResolvedTarget))
		{
			AddPropertyWatchInternal(ResolvedTarget, FName(*Item.PropertyPath), Item.Label, Item.Category);
		}
	}

	for (const FQuickWatchPresetCalloutItem& Item : Data->CalloutItems)
	{
		if (Item.TargetMode.Equals(TEXT("Class"), ESearchCase::IgnoreCase))
		{
			if (UClass* Cls = ResolveClassByQuery(Item.TargetQuery))
			{
				AddClassCalloutInternal(Cls, FName(*Item.PropertyPath), Item.Label);
			}
		}
		else if (!Item.TargetQuery.IsEmpty())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (It->GetActorNameOrLabel().Equals(Item.TargetQuery, ESearchCase::IgnoreCase) ||
				    It->GetName().Contains(Item.TargetQuery, ESearchCase::IgnoreCase))
				{
					AddActorCalloutInternal(*It, FName(*Item.PropertyPath), Item.Label);
					break;
				}
			}
		}
	}

	RebuildCalloutActorCache();
	++WatchRevision;
	UE_LOG(LogQuickWatch, Display, TEXT("QuickWatch: Loaded preset '%s' (%d HUD, %d 3D Callouts)"),
		*PresetName, Data->HudItems.Num(), Data->CalloutItems.Num());
	return true;
}

bool UQuickWatchSubsystem::DeletePreset(const FString& PresetName)
{
	if (PresetStore.Presets.Remove(PresetName) > 0)
	{
		if (PresetStore.AutoLoadPreset == PresetName) PresetStore.AutoLoadPreset.Empty();
		return QuickWatchPresets::SaveStore(PresetStore);
	}
	return false;
}

void UQuickWatchSubsystem::SetAutoLoadPreset(const FString& PresetName)
{
	PresetStore.AutoLoadPreset = PresetName;
	QuickWatchPresets::SaveStore(PresetStore);
}

FString UQuickWatchSubsystem::BuildSnapshotText() const
{
	FString Out = TEXT("=== QuickWatch Snapshot ===\n");
	for (const FWatchedPropertyEntry& E : WatchedProperties)
	{
		Out += FString::Printf(TEXT("[%s] %s.%s = %s\n"), *E.Category, *E.CachedObjectName, *E.DisplayLabel, *E.LastValue);
	}
	for (const FWatchedCustomGetterEntry& G : CustomGetters)
	{
		Out += FString::Printf(TEXT("[%s] %s = %s\n"), *G.Category, *G.DisplayLabel, *G.LastValue);
	}
	for (const TPair<FName, FWatchedManualEntry>& M : ManualValues)
	{
		Out += FString::Printf(TEXT("[%s] %s = %s\n"), *M.Value.Category, *M.Key.ToString(), *M.Value.Value);
	}
	return Out;
}

// ============================================================================
// Console Commands
// ============================================================================

#if !UE_BUILD_SHIPPING

static UWorld* ResolveGameWorld(UWorld* InWorld)
{
	if (InWorld && InWorld->IsGameWorld()) return InWorld;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if ((Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game) && Context.World())
			{
				return Context.World();
			}
		}
	}
	return nullptr;
}

static FAutoConsoleCommandWithWorldAndArgs CmdWatchMenu(
	TEXT("Watch.Menu"),
	TEXT("Toggle the QuickWatch Debug Menu (same as F7)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>()) Sub->ToggleMenuInternal();
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchCallouts(
	TEXT("Watch.Callouts"),
	TEXT("Toggle floating 3D World Callouts (same as F8)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>()) Sub->ToggleWorldCalloutsInternal();
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchPreset(
	TEXT("Watch.Preset"),
	TEXT("Load a saved QuickWatch preset: Watch.Preset Locomotion"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 1) return;
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>()) Sub->LoadPreset(Args[0]);
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchClear(
	TEXT("Watch.Clear"),
	TEXT("Clear all QuickWatch HUD pins and 3D Callouts."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>()) Sub->ClearAllInternal();
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchRecordStart(
	TEXT("Watch.Record.Start"),
	TEXT("Start recording a QuickWatch debugging session: Watch.Record.Start [SessionName]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>())
			{
				Sub->StartRecordingInternal(Args.Num() > 0 ? Args[0] : TEXT(""));
			}
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchRecordStop(
	TEXT("Watch.Record.Stop"),
	TEXT("Stop recording the current QuickWatch debugging session."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>()) Sub->StopRecordingInternal();
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchBookmark(
	TEXT("Watch.Bookmark"),
	TEXT("Insert a timeline bookmark: Watch.Bookmark <Label>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>())
			{
				Sub->AddBookmarkInternal(FString::Join(Args, TEXT(" ")));
			}
		}
	})
);

static FAutoConsoleCommandWithWorldAndArgs CmdWatchStats(
	TEXT("Watch.Stats"),
	TEXT("Log QuickWatch self-performance telemetry to the Output Log."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UWorld* GameWorld = ResolveGameWorld(World))
		{
			if (UQuickWatchSubsystem* Sub = GameWorld->GetSubsystem<UQuickWatchSubsystem>())
			{
				Sub->UpdatePerfMemoryEstimate();
				const FQuickWatchPerfStats& P = Sub->GetPerfStats();
				UE_LOG(LogQuickWatch, Display,
					TEXT("QuickWatch Perf | Capture: %.3fms (Avg %.3fms, Max %.3fms) | Mem: %.1f KB | Events: %llu (Dropped %llu) | Watches: %d | FnMonitors: %d | Watchpoints: %d"),
					P.LastCaptureTimeMs, P.AvgCaptureTimeMs, P.MaxCaptureTimeMs,
					static_cast<double>(P.EstimatedMemoryBytes) / 1024.0,
					P.TotalEventsCaptured, P.TotalEventsDropped,
					P.ActivePropertyWatches, P.ActiveFunctionMonitors, P.ActiveWatchpoints);
			}
		}
	})
);

#endif
