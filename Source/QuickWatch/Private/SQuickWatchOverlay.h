// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Framework/SlateDelegates.h"
#include "QuickWatchTypes.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SCompoundWidget.h"

class AActor;
class SScrollBox;
class SVerticalBox;
class SWrapBox;
class SEditableTextBox;
class SQuickWatchGraphWidget;
class SWindow;
class UQuickWatchSubsystem;
struct FSlateColorBrush;

#if !UE_BUILD_SHIPPING

class SQuickWatchOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SQuickWatchOverlay) {}
		SLATE_ARGUMENT(UQuickWatchSubsystem*, Subsystem)
	SLATE_END_ARGS()

	virtual ~SQuickWatchOverlay() override;

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void NotifyMenuStateChanged();
	void SelectActorExternal(AActor* NewActor);
	void DestroyDebugSuiteWindow();
	TSharedRef<SWidget> GetOrCreateDebugSuiteContent();

private:
	enum class EMenuTab : uint8
	{
		Inspect,
		Watch,
		Functions,
		Timeline,
		Compare,
		Network,
		Sessions,
		Presets,
		Settings
	};

	enum class EDiffFilter : uint8
	{
		All,
		Different,
		Identical,
		Missing
	};

	void OpenDebugSuiteWindow();
	void CloseDebugSuiteWindow(bool bSaveBounds = true);
	FText GetWindowWorldBadgeText() const;
	FText GetFooterTelemetryText() const;

	TSharedRef<SWidget> BuildHudPanel();
	TSharedRef<SWidget> BuildDebugMenuPanel();

	// Core v1.0 Tabs (implemented in SQuickWatchOverlay.cpp)
	TSharedRef<SWidget> BuildInspectTab();
	TSharedRef<SWidget> BuildActionsTab();
	TSharedRef<SWidget> BuildPresetsTab();

	// Unified v2.0 Suite Tabs (implemented in SQuickWatchOverlayTabs.cpp)
	TSharedRef<SWidget> BuildWatchTab();
	TSharedRef<SWidget> BuildFunctionsTab();
	TSharedRef<SWidget> BuildTimelineTab();
	TSharedRef<SWidget> BuildCompareTab();
	TSharedRef<SWidget> BuildNetworkTab();
	TSharedRef<SWidget> BuildSessionsTab();
	TSharedRef<SWidget> BuildSettingsTab();

	TSharedRef<SWidget> MakeColorButton(const FString& Label, const FLinearColor& Tint, FOnClicked OnClick);
	TSharedRef<SWidget> MakeTabButton(const FString& Label, EMenuTab Tab);
	TSharedRef<SWidget> MakeRailSectionLabel(const FString& Title);
	TSharedRef<SWidget> MakeRailTabButton(const FString& Label, EMenuTab Tab);

	EVisibility GetHudVisibility() const;
	EVisibility GetMenuVisibility() const;
	FText GetSelectedActorText() const;
	FText GetBreadcrumbText() const;
	FString BuildFullPath(const FString& LeafName) const;

	void SelectPlayerPawn();
	void SetStatusMessage(const FString& Msg);
	void RefreshActiveTab();

	// Rebuilders (v1.0)
	void RebuildHudRows();
	void RebuildActorList();
	void RebuildComponentChips();
	void RebuildPropertyList();
	void RebuildActionsList();
	void RebuildPresetsList();

	// Rebuilders (v2.0 - implemented in SQuickWatchOverlayTabs.cpp)
	void RebuildWatchTab();
	void UpdateGraphWidget();
	void RebuildFunctionsTab();
	void RebuildTimelineTab();
	void RebuildCompareTab();
	void RebuildNetworkTab();
	void RebuildSessionsTab();
	void RebuildSessionReplayView();
	void SyncSettingsInputs();

	void AddInspectorSectionHeader(const FString& Title, const FLinearColor& Color);
	void AddInspectorRow(
		const FString& LeafName,
		const FString& TypeTag,
		const FString& DefaultCategory,
		bool bCanDrillIn,
		bool bIsBool,
		bool bCanInlineEdit,
		int32 RowIdx
	);

	// Core Callbacks
	FReply OnSelectPlayerClicked();
	FReply OnAimPickClicked();
	FReply OnToggleActorPickerClicked();
	FReply OnDrillBackClicked();
	FReply OnToggleEnginePropsClicked();
	FReply OnToggleAllActionsClicked();
	FReply OnToggleHudClicked();
	FReply OnToggleFreezeClicked();
	FReply OnToggleStatsClicked();
	FReply OnCopySnapshotClicked();
	FReply OnClearAllClicked();
	FReply OnCloseMenuClicked();
	FReply OnSavePresetClicked();
	FReply OnToggleWorldCalloutsClicked();
	FReply OnToggleQuietModeClicked();
	FReply OnCycleCalloutFocusClicked();
	void OnPropertySearchChanged(const FText& NewText);
	void OnActorSearchChanged(const FText& NewText);

	TWeakObjectPtr<UQuickWatchSubsystem> WeakSubsystem;
	TWeakObjectPtr<AActor> SelectedActor;
	TArray<FString> DrillPath;

	// Detached Floating OS Window (Movable / Resizable / Maximizable / Multi-Monitor)
	TSharedPtr<SWindow> DebugSuiteWindow;
	TSharedPtr<SWidget> DebugSuiteContent;
	FVector2D LastWindowSize = FVector2D(980.f, 700.f);
	FVector2D LastWindowPos = FVector2D::ZeroVector;
	bool bHasSavedWindowPos = false;
	bool bSuppressWindowCloseCallback = false;

	EMenuTab ActiveTab = EMenuTab::Inspect;
	FString PropertySearchFilter;
	FString ActorSearchFilter;
	FString EditingFullPath;
	FString StatusMessage;
	double StatusMessageTime = -10.0;

	// Revision & zero-flicker change trackers
	uint32 CachedWatchRevision = MAX_uint32;
	uint32 CachedActionRevision = MAX_uint32;
	int32 CachedWatchpointCount = -1;
	int32 CachedTimelineCount = -1;
	int32 CachedFunctionHistoryCount = -1;
	double LastTimelineRebuildTime = 0.0;

	bool bShowActorPicker = false;
	bool bShowEngineProps = false;
	bool bBlueprintOnlyProps = false;
	bool bShowAllCallableActions = false;
	bool bWasMenuOpen = false;
	bool bShowMoreTools = false;
	bool bShowCompareTools = false;

	// Cached initial values before live Edit/Flip so developers can 1-click Reset
	TMap<FString, FString> InitialPropertyValues;

	// v2.0 Tab State
	bool bWatchChangedOnly = false;
	int32 ActiveGraphWatchIndex = 0;
	FString WatchpointPropInput;
	FString WatchpointValueInput;
	EQuickWatchCompareOp WatchpointOp = EQuickWatchCompareOp::Less;

	FString FunctionSearchFilter;
	bool bShowEngineFunctions = false;
	bool bOnlyOutputPinFunctions = true;

	FString TimelineSearchFilter;
	FString BookmarkInput;

	TWeakObjectPtr<UObject> CompareObjectA;
	TWeakObjectPtr<UObject> CompareObjectB;
	FQuickWatchObjectDiffResult LastDiffResult;
	EDiffFilter ActiveDiffFilter = EDiffFilter::All;

	FString NetworkSearchFilter;

	FString LoadedSessionPathA;
	FString LoadedSessionPathB;
	FString SessionCompareOutput;

	// Interactive Session Replay Scrubber state
	bool bHasReplaySession = false;
	FQuickWatchSessionData ReplaySession;
	FString ReplaySessionLabel;
	double ReplayCursorSeconds = 0.0;
	double ReplayDurationSeconds = 0.0;
	bool bReplayPlaying = false;
	double LastReplayUiRefreshTime = 0.0;

	// v1.0 Widget Refs
	TSharedPtr<SVerticalBox> HudRowsBox;
	TSharedPtr<SScrollBox> ActorListScrollBox;
	TSharedPtr<SWrapBox> ComponentsWrapBox;
	TSharedPtr<SScrollBox> PropertyScrollBox;
	TSharedPtr<SScrollBox> ActionsScrollBox;
	TSharedPtr<SScrollBox> PresetsScrollBox;
	TSharedPtr<SEditableTextBox> PresetNameTextBox;

	// v2.0 Widget Refs
	TSharedPtr<SScrollBox> WatchListScrollBox;
	TSharedPtr<SQuickWatchGraphWidget> GraphWidget;
	TSharedPtr<SEditableTextBox> WatchpointPropTextBox;
	TSharedPtr<SEditableTextBox> WatchpointValueTextBox;

	TSharedPtr<SScrollBox> FunctionsBrowserScrollBox;
	TSharedPtr<SScrollBox> TimelineScrollBox;
	TSharedPtr<SEditableTextBox> BookmarkTextBox;
	TSharedPtr<SScrollBox> CompareScrollBox;
	TSharedPtr<SScrollBox> NetworkScrollBox;
	TSharedPtr<SScrollBox> SessionsScrollBox;
	TSharedPtr<SVerticalBox> SessionReplayContentBox;

	TSharedPtr<SEditableTextBox> SettingsSampleHzBox;
	TSharedPtr<SEditableTextBox> SettingsPrecisionBox;
	TSharedPtr<SEditableTextBox> SettingsMaxTimelineBox;
	TSharedPtr<SEditableTextBox> SettingsMaxGraphBox;
	TSharedPtr<SEditableTextBox> SettingsFontSizeBox;

	TSharedPtr<FSlateColorBrush> PanelBgBrush;
	TSharedPtr<FSlateColorBrush> HeaderBgBrush;
	TSharedPtr<FSlateColorBrush> RailBgBrush;
	TSharedPtr<FSlateColorBrush> RailActiveBgBrush;
	TSharedPtr<FSlateColorBrush> FooterBgBrush;
	TSharedPtr<FSlateColorBrush> CardBgBrush;
	TSharedPtr<FSlateColorBrush> RowEvenBrush;
	TSharedPtr<FSlateColorBrush> RowOddBrush;
	TSharedPtr<FSlateColorBrush> BorderBrush;
	TSharedPtr<FSlateColorBrush> DividerBrush;
	TSharedPtr<FSlateColorBrush> AccentStripBrush;
	TSharedPtr<FSlateColorBrush> VioletAccentBrush;

	FButtonStyle NeutralBtnStyle;
	FButtonStyle RailBtnStyle;
};

#endif
