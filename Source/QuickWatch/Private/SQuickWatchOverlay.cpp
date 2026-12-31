// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "SQuickWatchOverlay.h"

#if !UE_BUILD_SHIPPING

#include "Brushes/SlateColorBrush.h"
#include "CollisionQueryParams.h"
#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "QuickWatchPresets.h"
#include "QuickWatchReflection.h"
#include "QuickWatchSubsystem.h"
#include "QuickWatchTheme.h"
#include "SQuickWatchGraphWidget.h"
#include "SQuickWatchWorldCallouts.h"
#include "Styling/CoreStyle.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

SQuickWatchOverlay::~SQuickWatchOverlay()
{
	DestroyDebugSuiteWindow();
}

void SQuickWatchOverlay::Construct(const FArguments& InArgs)
{
	WeakSubsystem = InArgs._Subsystem;

	PanelBgBrush      = MakeShared<FSlateColorBrush>(QuickWatchTheme::PanelBg);
	HeaderBgBrush     = MakeShared<FSlateColorBrush>(QuickWatchTheme::HeaderBg);
	RailBgBrush       = MakeShared<FSlateColorBrush>(QuickWatchTheme::RailBg);
	RailActiveBgBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::RailActiveBg);
	FooterBgBrush     = MakeShared<FSlateColorBrush>(QuickWatchTheme::FooterBg);
	CardBgBrush       = MakeShared<FSlateColorBrush>(QuickWatchTheme::CardBg);
	RowEvenBrush      = MakeShared<FSlateColorBrush>(QuickWatchTheme::RowEvenBg);
	RowOddBrush       = MakeShared<FSlateColorBrush>(QuickWatchTheme::RowOddBg);
	BorderBrush       = MakeShared<FSlateColorBrush>(QuickWatchTheme::BorderColor);
	DividerBrush      = MakeShared<FSlateColorBrush>(QuickWatchTheme::DividerColor);
	AccentStripBrush  = MakeShared<FSlateColorBrush>(QuickWatchTheme::AccentCyan);
	VioletAccentBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::AccentViolet);

	NeutralBtnStyle.SetNormal(FSlateColorBrush(FLinearColor(0.85f, 0.85f, 0.85f, 1.f)));
	NeutralBtnStyle.SetHovered(FSlateColorBrush(FLinearColor(1.0f, 1.0f, 1.0f, 1.f)));
	NeutralBtnStyle.SetPressed(FSlateColorBrush(FLinearColor(0.65f, 0.65f, 0.65f, 1.f)));
	NeutralBtnStyle.SetNormalPadding(FMargin(8.f, 4.f));
	NeutralBtnStyle.SetPressedPadding(FMargin(8.f, 5.f, 8.f, 3.f));

	RailBtnStyle.SetNormal(FSlateColorBrush(FLinearColor::White));
	RailBtnStyle.SetHovered(FSlateColorBrush(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f)));
	RailBtnStyle.SetPressed(FSlateColorBrush(FLinearColor(0.80f, 0.88f, 0.96f, 1.0f)));
	RailBtnStyle.SetNormalPadding(FMargin(0.f));
	RailBtnStyle.SetPressedPadding(FMargin(0.f));

	// Viewport overlay hosts only the lightweight HUD and 3D World Callouts.
	// The Debug Suite v2.0 lives in the dockable Editor tab (or topmost floating SWindow in standalone).
	ChildSlot
	[
		SNew(SOverlay)

		// Floating 3D World Callouts (drawn behind HUD)
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SQuickWatchWorldCallouts)
			.Subsystem(WeakSubsystem.Get())
		]

		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(18.f)
		[
			BuildHudPanel()
		]
	];

	RebuildHudRows();
}

TSharedRef<SWidget> SQuickWatchOverlay::BuildHudPanel()
{
	return SNew(SBorder)
		.BorderImage(BorderBrush.Get())
		.Padding(1.f)
		.Visibility(this, &SQuickWatchOverlay::GetHudVisibility)
		[
			SNew(SBorder)
			.BorderImage(PanelBgBrush.Get())
			.Padding(0.f)
			[
				SNew(SVerticalBox)

				// Dual-Tone Futuristic Energy Beam
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.55f)
					[
						SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(VioletAccentBrush.Get()) ]
					]
					+ SHorizontalBox::Slot().FillWidth(0.45f)
					[
						SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(AccentStripBrush.Get()) ]
					]
				]

				// HUD Header
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(12.f, 8.f, 12.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FText::FromString((S && S->IsFrozen()) ? TEXT("QW // FROZEN") : TEXT("QW // LIVE HUD"));
						})
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsFrozen()) ? QuickWatchTheme::AccentAmber : QuickWatchTheme::AccentCyan);
						})
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SSpacer).Size(FVector2D(20.f, 1.f))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							const FString MenuK = S ? S->GetSettings().ToggleMenuKey.ToDisplayString() : TEXT("F7");
							const FString CalloutK = S ? S->GetSettings().ToggleCalloutsKey.ToDisplayString() : TEXT("F8");
							return FText::FromString(FString::Printf(TEXT("[%s] Suite  |  [%s] 3D"), *MenuK, *CalloutK));
						})
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextMuted)
					]
				]

				// HUD Rows
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(8.f, 0.f, 8.f, 8.f)
				[
					SAssignNew(HudRowsBox, SVerticalBox)
				]
			]
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::BuildDebugMenuPanel()
{
	return SNew(SBorder)
		.BorderImage(PanelBgBrush.Get())
		.Clipping(EWidgetClipping::ClipToBounds)
		.Padding(0.f)
		[
			SNew(SVerticalBox)

			// Futuristic Dual-Tone Energy Beam (Electric Violet -> Plasma Cyan)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.55f)
				[
					SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(VioletAccentBrush.Get()) ]
				]
				+ SHorizontalBox::Slot().FillWidth(0.45f)
				[
					SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(AccentStripBrush.Get()) ]
				]
			]

			// Futuristic Command Deck Header
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(HeaderBgBrush.Get())
				.Padding(FMargin(14.f, 10.f, 14.f, 8.f))
				[
					SNew(SHorizontalBox)

					// Title + Live Status Beacon + Net Mode Pill + Dynamic Hotkeys
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT("QUICKWATCH")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
								.ColorAndOpacity(QuickWatchTheme::TextPrimary)
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
							[
								SNew(SBorder)
								.BorderImage(BorderBrush.Get())
								.Padding(1.f)
								[
									SNew(SBorder)
									.BorderImage(CardBgBrush.Get())
									.Padding(FMargin(6.f, 1.f))
									[
										SNew(STextBlock)
										.Text_Lambda([this]()
										{
											const UQuickWatchSubsystem* S = WeakSubsystem.Get();
											if (S && S->IsRecording()) return FText::FromString(TEXT("● REC"));
											if (S && S->IsFrozen()) return FText::FromString(TEXT("● FROZEN"));
											return FText::FromString(TEXT("● LIVE"));
										})
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
										.ColorAndOpacity_Lambda([this]()
										{
											const UQuickWatchSubsystem* S = WeakSubsystem.Get();
											if (S && S->IsRecording()) return FSlateColor(QuickWatchTheme::DangerRed);
											if (S && S->IsFrozen()) return FSlateColor(QuickWatchTheme::AccentAmber);
											return FSlateColor(QuickWatchTheme::AccentGreen);
										})
									]
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
							[
								SNew(SBorder)
								.BorderImage(BorderBrush.Get())
								.Padding(1.f)
								[
									SNew(SBorder)
									.BorderImage(CardBgBrush.Get())
									.Padding(FMargin(6.f, 1.f))
									[
										SNew(STextBlock)
										.Text(this, &SQuickWatchOverlay::GetWindowWorldBadgeText)
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
										.ColorAndOpacity(QuickWatchTheme::AccentCyan)
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								const FString MenuK = S ? S->GetSettings().ToggleMenuKey.ToDisplayString() : TEXT("F7");
								const FString CalloutK = S ? S->GetSettings().ToggleCalloutsKey.ToDisplayString() : TEXT("F8");
								const FString FocusK = S ? S->GetSettings().CycleFocusKey.ToDisplayString() : TEXT("F6");
								return FText::FromString(FString::Printf(TEXT("Toggle: %s  •  3D Callouts: %s  •  Focus: %s  (rebind in Settings)"), *MenuK, *CalloutK, *FocusK));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(QuickWatchTheme::TextMuted)
						]
					]

					// Essential Quick Controls (clean single row; extra tools collapse under More)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Pause or resume live value updates")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsFrozen()) ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnToggleFreezeClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsFrozen()) ? TEXT("Resume") : TEXT("Freeze"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show or hide the top-left pinned HUD overlay")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsOverlayVisible()) ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnToggleHudClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsOverlayVisible()) ? TEXT("HUD: ON") : TEXT("HUD: OFF"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Toggle 3D floating debug labels above actors")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->AreWorldCalloutsEnabled()) ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnToggleWorldCalloutsClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								const bool bOn = S && S->AreWorldCalloutsEnabled();
								return FText::FromString(bOn ? TEXT("3D: ON") : TEXT("3D: OFF"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Record a debug session timeline to export later")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsRecording()) ? QuickWatchTheme::BtnDanger : QuickWatchTheme::BtnDefault);
						})
						.OnClicked_Lambda([this]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (S->IsRecording()) { S->StopRecordingInternal(); SetStatusMessage(TEXT("Recording stopped.")); }
								else { S->StartRecordingInternal(); SetStatusMessage(TEXT("Session recording started.")); }
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsRecording()) ? TEXT("Stop Rec") : TEXT("Rec"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show or hide extra HUD & 3D Callout tools")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							return FSlateColor(bShowMoreTools ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault);
						})
						.OnClicked_Lambda([this]()
						{
							bShowMoreTools = !bShowMoreTools;
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								return FText::FromString(bShowMoreTools ? TEXT("More -") : TEXT("More +"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(3.f, 0.f, 0.f, 0.f)
					[
						MakeColorButton(TEXT("Clear"), QuickWatchTheme::BtnDanger, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnClearAllClicked))
					]
				]
			]

			// Collapsible Extra Tools Strip (hidden by default to keep UI clean & readable)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(HeaderBgBrush.Get())
				.Padding(FMargin(14.f, 0.f, 14.f, 8.f))
				.Visibility_Lambda([this]() { return bShowMoreTools ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(SWrapBox)
					.UseAllottedSize(true)
					.InnerSlotPadding(FVector2D(6.f, 4.f))
					+ SWrapBox::Slot()
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show Min/Max range next to numeric HUD values")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsShowingStats()) ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnToggleStatsClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsShowingStats()) ? TEXT("Min/Max: ON") : TEXT("Min/Max: OFF"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SWrapBox::Slot()
					[
						MakeColorButton(TEXT("Copy HUD Log"), QuickWatchTheme::BtnDefault, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnCopySnapshotClicked))
					]
					+ SWrapBox::Slot()
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show 3D labels only on the focused actor or on all matching actors")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsCalloutQuietMode()) ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnToggleQuietModeClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsCalloutQuietMode()) ? TEXT("3D Mode: Focus Only") : TEXT("3D Mode: Show All"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SWrapBox::Slot()
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity(QuickWatchTheme::BtnAmber)
						.ToolTipText(FText::FromString(TEXT("Cycle 3D focus to the next tracked actor")))
						.OnClicked(this, &SQuickWatchOverlay::OnCycleCalloutFocusClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								const FString KeyStr = S ? S->GetSettings().CycleFocusKey.ToDisplayString() : TEXT("F6");
								return FText::FromString(FString::Printf(TEXT("Next Actor [%s]"), *KeyStr));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
			]

			// Hairline horizontal divider under command ribbon
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SBorder).BorderImage(DividerBrush.Get())
				]
			]

			// Main Split Workbench: Futuristic Left Telemetry Spine + Flexible Workspace
			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNew(SHorizontalBox)

				// Left Navigation Rail
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(142.f)
					[
						SNew(SBorder)
						.BorderImage(RailBgBrush.Get())
						.Padding(FMargin(0.f, 10.f, 0.f, 10.f))
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot() [ MakeRailSectionLabel(TEXT("// RUNTIME")) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Inspect"), EMenuTab::Inspect) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Watch"), EMenuTab::Watch) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Functions"), EMenuTab::Functions) ]
							+ SScrollBox::Slot() [ MakeRailSectionLabel(TEXT("// ANALYSIS")) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Timeline"), EMenuTab::Timeline) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Compare"), EMenuTab::Compare) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Network"), EMenuTab::Network) ]
							+ SScrollBox::Slot() [ MakeRailSectionLabel(TEXT("// SYSTEM")) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Sessions"), EMenuTab::Sessions) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Presets"), EMenuTab::Presets) ]
							+ SScrollBox::Slot() [ MakeRailTabButton(TEXT("Settings"), EMenuTab::Settings) ]
						]
					]
				]

				// Vertical hairline divider
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox).WidthOverride(1.f)
					[
						SNew(SBorder).BorderImage(DividerBrush.Get())
					]
				]

				// Right Active Workspace (fills remaining width/height as tab resizes)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SWidgetSwitcher)
					.Clipping(EWidgetClipping::ClipToBounds)
					.WidgetIndex_Lambda([this]() { return static_cast<int32>(ActiveTab); })
					+ SWidgetSwitcher::Slot() [ BuildInspectTab() ]
					+ SWidgetSwitcher::Slot() [ BuildWatchTab() ]
					+ SWidgetSwitcher::Slot() [ BuildFunctionsTab() ]
					+ SWidgetSwitcher::Slot() [ BuildTimelineTab() ]
					+ SWidgetSwitcher::Slot() [ BuildCompareTab() ]
					+ SWidgetSwitcher::Slot() [ BuildNetworkTab() ]
					+ SWidgetSwitcher::Slot() [ BuildSessionsTab() ]
					+ SWidgetSwitcher::Slot() [ BuildPresetsTab() ]
					+ SWidgetSwitcher::Slot() [ BuildSettingsTab() ]
				]
			]

			// Footer Status & Live Telemetry Strip
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SBorder).BorderImage(DividerBrush.Get())
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FooterBgBrush.Get())
				.Padding(FMargin(14.f, 5.f, 14.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity_Lambda([this]()
						{
							return (FPlatformTime::Seconds() - StatusMessageTime < 3.5)
								? QuickWatchTheme::AccentGreen
								: QuickWatchTheme::TextMuted;
						})
						.Text_Lambda([this]()
						{
							return (FPlatformTime::Seconds() - StatusMessageTime < 3.5)
								? FText::FromString(StatusMessage)
								: FText::FromString(TEXT("QuickWatch  •  Ready"));
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::AccentCyan)
						.Text(this, &SQuickWatchOverlay::GetFooterTelemetryText)
					]
				]
			]
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::BuildInspectTab()
{
	return SNew(SVerticalBox)

		// Quick Start Hint (Beginner-friendly 1-liner)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Pick an actor below, click a component, then use + Pin (HUD), 3D (float in world), or > (open inside).")))
			.AutoWrapText(true)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		]

		// Target Selector Card
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(10.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Text(this, &SQuickWatchOverlay::GetSelectedActorText)
						.ToolTipText(this, &SQuickWatchOverlay::GetSelectedActorText)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Clipping(EWidgetClipping::ClipToBounds)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Player"), QuickWatchTheme::BtnActive, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnSelectPlayerClicked))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(2.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Toggle interactive Aim Picker — hover any actor in the viewport and Left-Click (or press Enter) to inspect it.")))
						.ButtonColorAndOpacity_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsAimPickActive()) ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnAmber);
						})
						.OnClicked(this, &SQuickWatchOverlay::OnAimPickClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsAimPickActive()) ? TEXT("Picking...") : TEXT("Aim Pick"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Actors"), QuickWatchTheme::BtnDefault, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnToggleActorPickerClicked))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(2.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show snapshot & actor comparison tools")))
						.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bShowCompareTools ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault); })
						.OnClicked_Lambda([this]()
						{
							bShowCompareTools = !bShowCompareTools;
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(bShowCompareTools ? TEXT("Compare -") : TEXT("Compare +")); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
				// Collapsible Snapshot & Compare Tools (Hidden by default to keep Inspect clean)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					.Visibility_Lambda([this]() { return bShowCompareTools ? EVisibility::Visible : EVisibility::Collapsed; })
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						MakeColorButton(TEXT("Save Snapshot"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (AActor* Act = SelectedActor.Get())
								{
									const uint32 SnapId = S->CaptureAndStoreSnapshot(Act, FString::Printf(TEXT("%s_Snap"), *Act->GetActorNameOrLabel()));
									SetStatusMessage(FString::Printf(TEXT("Captured snapshot #%u (%s)"), SnapId, *Act->GetActorNameOrLabel()));
								}
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						MakeColorButton(TEXT("Set Compare A"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (AActor* Act = SelectedActor.Get())
							{
								CompareObjectA = Act;
								SetStatusMessage(FString::Printf(TEXT("Compare A = %s"), *Act->GetActorNameOrLabel()));
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						MakeColorButton(TEXT("Set Compare B"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (AActor* Act = SelectedActor.Get())
							{
								CompareObjectB = Act;
								SetStatusMessage(FString::Printf(TEXT("Compare B = %s"), *Act->GetActorNameOrLabel()));
							}
							return FReply::Handled();
						}))
					]
				]

				// Expandable Actor Picker Drawer
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return bShowActorPicker ? EVisibility::Visible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SEditableTextBox)
						.HintText(FText::FromString(TEXT("Search actors in level...")))
						.OnTextChanged(this, &SQuickWatchOverlay::OnActorSearchChanged)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MaxDesiredHeight(150.f)
						[
							SAssignNew(ActorListScrollBox, SScrollBox)
						]
					]
				]
			]
		]

		// Resizable Vertical Splitter: Actor & Components (top) <-> Variables & Properties (bottom), like UE Details panel
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 2.f, 14.f, 4.f)
		[
			SNew(SSplitter)
			.Orientation(Orient_Vertical)
			.PhysicalSplitterHandleSize(5.f)
			.HitDetectionSplitterHandleSize(9.f)

			// Top Pane: Actor & Components (drag divider below to expand or shrink)
			+ SSplitter::Slot()
			.Value(0.24f)
			.MinSize(56.f)
			[
				SNew(SBorder)
				.BorderImage(CardBgBrush.Get())
				.Padding(FMargin(8.f, 6.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.f, 0.f, 0.f, 4.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("ACTOR & COMPONENTS")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity(QuickWatchTheme::TextMuted)
					]
					+ SVerticalBox::Slot()
					.FillHeight(1.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(ComponentsWrapBox, SWrapBox)
							.UseAllottedSize(true)
							.InnerSlotPadding(FVector2D(5.f, 5.f))
						]
					]
				]
			]

			// Bottom Pane: Breadcrumb + Search + Property List
			+ SSplitter::Slot()
			.Value(0.76f)
			.MinSize(120.f)
			[
				SNew(SVerticalBox)

				// Breadcrumb Bar
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 6.f)
				[
					SNew(SBorder)
					.BorderImage(CardBgBrush.Get())
					.Padding(FMargin(8.f, 5.f))
					.Visibility_Lambda([this]() { return DrillPath.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(0.f, 0.f, 8.f, 0.f)
						[
							MakeColorButton(TEXT("< Back"), QuickWatchTheme::BtnDefault, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnDrillBackClicked))
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(this, &SQuickWatchOverlay::GetBreadcrumbText)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::AccentAmber)
						]
					]
				]

				// Search + Engine Toggle
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 4.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SEditableTextBox)
						.HintText(FText::FromString(TEXT("Search variables or output functions (health, speed, ammo...)")))
						.OnTextChanged(this, &SQuickWatchOverlay::OnPropertySearchChanged)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show only Blueprint-created variables (hides C++ native properties)")))
						.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bBlueprintOnlyProps ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault); })
						.OnClicked_Lambda([this]()
						{
							bBlueprintOnlyProps = !bBlueprintOnlyProps;
							RebuildPropertyList();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(bBlueprintOnlyProps ? TEXT("BP Only: ON") : TEXT("BP Only: OFF")); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Show or hide built-in Unreal Engine base properties (Transform, Tick, Replication, etc.)")))
						.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bShowEngineProps ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault); })
						.OnClicked(this, &SQuickWatchOverlay::OnToggleEnginePropsClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(bShowEngineProps ? TEXT("Engine Internals: ON") : TEXT("Engine Internals: OFF")); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]

				// Property List
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					SAssignNew(PropertyScrollBox, SScrollBox)
				]
			]
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::BuildActionsTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 8.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Zero-param functions in 'QuickWatch' category, 'QW_' prefix, or QUICK_WATCH_ACTION appear here automatically.")))
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextSecondary)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.ButtonStyle(&NeutralBtnStyle)
					.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bShowAllCallableActions ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault); })
					.OnClicked(this, &SQuickWatchOverlay::OnToggleAllActionsClicked)
					[
						SNew(STextBlock)
						.Text_Lambda([this]() { return FText::FromString(bShowAllCallableActions ? TEXT("All BP Fns: ON") : TEXT("All BP Fns: OFF")); })
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
				]
			]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(ActionsScrollBox, SScrollBox)
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::BuildPresetsTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 8.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(10.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("SAVE CURRENT HUD PINS & 3D CALLOUTS AS PRESET")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::AccentCyan)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.Padding(0.f, 0.f, 6.f, 0.f)
					[
						SAssignNew(PresetNameTextBox, SEditableTextBox)
						.HintText(FText::FromString(TEXT("Preset name (e.g. Locomotion, Combat, AI)")))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						MakeColorButton(TEXT("Save Preset"), QuickWatchTheme::BtnPinned, FOnClicked::CreateSP(this, &SQuickWatchOverlay::OnSavePresetClicked))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Saved in Config/QuickWatch/Presets.json (shareable via Git)")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(QuickWatchTheme::TextMuted)
				]
			]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(PresetsScrollBox, SScrollBox)
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::MakeColorButton(const FString& Label, const FLinearColor& Tint, FOnClicked OnClick)
{
	return SNew(SButton)
		.ButtonStyle(&NeutralBtnStyle)
		.ButtonColorAndOpacity(Tint)
		.OnClicked(OnClick)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.ColorAndOpacity(QuickWatchTheme::TextPrimary)
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::MakeTabButton(const FString& Label, EMenuTab Tab)
{
	return MakeRailTabButton(Label, Tab);
}

TSharedRef<SWidget> SQuickWatchOverlay::MakeRailSectionLabel(const FString& Title)
{
	return SNew(SBox)
		.Padding(FMargin(14.f, 10.f, 10.f, 4.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Title))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 7))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
}

TSharedRef<SWidget> SQuickWatchOverlay::MakeRailTabButton(const FString& Label, EMenuTab Tab)
{
	return SNew(SButton)
		.ButtonStyle(&RailBtnStyle)
		.ButtonColorAndOpacity_Lambda([this, Tab]()
		{
			return FSlateColor(ActiveTab == Tab ? QuickWatchTheme::RailActiveBg : QuickWatchTheme::RailBg);
		})
		.ContentPadding(FMargin(0.f))
		.OnClicked_Lambda([this, Tab]()
		{
			ActiveTab = Tab;
			RefreshActiveTab();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(3.f)
				.HeightOverride(30.f)
				[
					SNew(SBorder)
					.BorderImage(VioletAccentBrush.Get())
					.Visibility_Lambda([this, Tab]() { return ActiveTab == Tab ? EVisibility::Visible : EVisibility::Hidden; })
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(11.f, 0.f, 8.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity_Lambda([this, Tab]()
				{
					return FSlateColor(ActiveTab == Tab ? QuickWatchTheme::AccentCyan : QuickWatchTheme::TextSecondary);
				})
			]
		];
}

FText SQuickWatchOverlay::GetWindowWorldBadgeText() const
{
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	const UWorld* World = Sub ? Sub->GetWorld() : nullptr;
	if (!World)
	{
		return FText::FromString(TEXT("NO WORLD"));
	}

	switch (World->GetNetMode())
	{
	case NM_DedicatedServer: return FText::FromString(TEXT("DEDICATED SERVER"));
	case NM_ListenServer:    return FText::FromString(TEXT("LISTEN SERVER"));
	case NM_Client:          return FText::FromString(TEXT("CLIENT"));
	default:                 return FText::FromString(TEXT("STANDALONE"));
	}
}

FText SQuickWatchOverlay::GetFooterTelemetryText() const
{
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return FText::GetEmpty();
	}

	const FQuickWatchPerfStats& Stats = Sub->GetPerfStats();
	const float MemKB = static_cast<float>(Stats.EstimatedMemoryBytes) / 1024.0f;
	return FText::FromString(FString::Printf(
		TEXT("%.2f ms  |  %.1f KB  |  %d watches  |  %llu events"),
		Stats.AvgCaptureTimeMs,
		MemKB,
		Sub->GetWatchedProperties().Num(),
		static_cast<unsigned long long>(Stats.TotalEventsCaptured)
	));
}

TSharedRef<SWidget> SQuickWatchOverlay::GetOrCreateDebugSuiteContent()
{
	if (!DebugSuiteContent.IsValid())
	{
		DebugSuiteContent = BuildDebugMenuPanel();
	}
	return DebugSuiteContent.ToSharedRef();
}

void SQuickWatchOverlay::OpenDebugSuiteWindow()
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	if (DebugSuiteWindow.IsValid())
	{
		DebugSuiteWindow->ShowWindow();
		DebugSuiteWindow->BringToFront();
		return;
	}

	TSharedRef<SWidget> ContentRef = GetOrCreateDebugSuiteContent();

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(FText::FromString(TEXT("QuickWatch")))
		.ClientSize(LastWindowSize)
		.MinWidth(560.f)
		.MinHeight(420.f)
		.SizingRule(ESizingRule::UserSized)
		.SupportsMaximize(true)
		.SupportsMinimize(true)
		.CreateTitleBar(true)
		.IsInitiallyMaximized(false)
		.IsTopmostWindow(true)
		.AutoCenter(bHasSavedWindowPos ? EAutoCenter::None : EAutoCenter::PreferredWorkArea)
		.ScreenPosition(bHasSavedWindowPos ? LastWindowPos : FVector2D::ZeroVector)
		.HasCloseButton(true)
		.FocusWhenFirstShown(true)
		.UseOSWindowBorder(true)
		[
			ContentRef
		];

	DebugSuiteWindow = Window;

	Window->SetOnWindowClosed(FOnWindowClosed::CreateLambda([this](const TSharedRef<SWindow>& ClosedWindow)
	{
		LastWindowSize = ClosedWindow->GetSizeInScreen();
		LastWindowPos = ClosedWindow->GetPositionInScreen();
		bHasSavedWindowPos = true;

		DebugSuiteWindow.Reset();

		if (!bSuppressWindowCloseCallback)
		{
			if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
			{
				if (Sub->IsMenuOpen())
				{
					Sub->SetMenuOpenInternal(false);
				}
			}
		}
	}));

	FSlateApplication::Get().AddWindow(Window, true);
}

void SQuickWatchOverlay::CloseDebugSuiteWindow(bool bSaveBounds)
{
	if (!DebugSuiteWindow.IsValid())
	{
		return;
	}

	if (bSaveBounds)
	{
		LastWindowSize = DebugSuiteWindow->GetSizeInScreen();
		LastWindowPos = DebugSuiteWindow->GetPositionInScreen();
		bHasSavedWindowPos = true;
	}

	TSharedPtr<SWindow> WinToClose = DebugSuiteWindow;
	DebugSuiteWindow.Reset();

	bSuppressWindowCloseCallback = true;
	WinToClose->RequestDestroyWindow();
	bSuppressWindowCloseCallback = false;
}

void SQuickWatchOverlay::DestroyDebugSuiteWindow()
{
	CloseDebugSuiteWindow(false);
	DebugSuiteContent.Reset();
}

void SQuickWatchOverlay::RefreshActiveTab()
{
	switch (ActiveTab)
	{
	case EMenuTab::Inspect:   RebuildPropertyList(); break;
	case EMenuTab::Watch:     RebuildWatchTab(); UpdateGraphWidget(); break;
	case EMenuTab::Functions: RebuildActionsList(); RebuildFunctionsTab(); break;
	case EMenuTab::Timeline:  RebuildTimelineTab(); break;
	case EMenuTab::Compare:   RebuildCompareTab(); break;
	case EMenuTab::Network:   RebuildNetworkTab(); break;
	case EMenuTab::Sessions:  RebuildSessionsTab(); break;
	case EMenuTab::Presets:   RebuildPresetsList(); break;
	case EMenuTab::Settings:  SyncSettingsInputs(); break;
	}
}

void SQuickWatchOverlay::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	Sub->PruneInvalidEntriesIfNeeded(InCurrentTime);

	const bool bWatchChanged = (CachedWatchRevision != Sub->GetWatchRevision());
	if (bWatchChanged)
	{
		CachedWatchRevision = Sub->GetWatchRevision();
		RebuildHudRows();
	}

	if (CachedActionRevision != Sub->GetActionRevision())
	{
		CachedActionRevision = Sub->GetActionRevision();
		if (Sub->IsMenuOpen() && ActiveTab == EMenuTab::Functions)
		{
			RebuildActionsList();
		}
	}

	if (Sub->IsMenuOpen())
	{
		if (!bWasMenuOpen)
		{
			if (!SelectedActor.IsValid())
			{
				SelectPlayerPawn();
			}
			else
			{
				RebuildComponentChips();
				RefreshActiveTab();
			}
		}
		else if (ActiveTab == EMenuTab::Watch)
		{
			const int32 CurrentWpCount = Sub->GetWatchpointRules().Num();
			if (bWatchChanged || CachedWatchpointCount != CurrentWpCount)
			{
				CachedWatchpointCount = CurrentWpCount;
				RebuildWatchTab();
			}
			UpdateGraphWidget();
		}
		else if (ActiveTab == EMenuTab::Timeline)
		{
			const int32 CurrentTimelineCount = Sub->GetTimelineEvents().Num();
			if (CurrentTimelineCount != CachedTimelineCount && (InCurrentTime - LastTimelineRebuildTime) >= 0.35)
			{
				CachedTimelineCount = CurrentTimelineCount;
				LastTimelineRebuildTime = InCurrentTime;
				RebuildTimelineTab();
			}
		}
		else if (ActiveTab == EMenuTab::Functions)
		{
			const int32 CurrentCallCount = Sub->GetFunctionCallHistory().Num();
			if (CurrentCallCount != CachedFunctionHistoryCount)
			{
				CachedFunctionHistoryCount = CurrentCallCount;
				RebuildFunctionsTab();
			}
		}
		else if (ActiveTab == EMenuTab::Sessions && bHasReplaySession && bReplayPlaying)
		{
			ReplayCursorSeconds += static_cast<double>(InDeltaTime);
			if (ReplayCursorSeconds >= ReplayDurationSeconds)
			{
				ReplayCursorSeconds = ReplayDurationSeconds;
				bReplayPlaying = false;
			}
			if ((InCurrentTime - LastReplayUiRefreshTime) >= 0.1 || !bReplayPlaying)
			{
				LastReplayUiRefreshTime = InCurrentTime;
				RebuildSessionReplayView();
			}
		}
	}
	bWasMenuOpen = Sub->IsMenuOpen();
}

void SQuickWatchOverlay::NotifyMenuStateChanged()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		if (Sub->IsMenuOpen())
		{
#if !WITH_EDITOR
			OpenDebugSuiteWindow();
#endif
			if (!SelectedActor.IsValid())
			{
				SelectPlayerPawn();
			}
			else
			{
				RebuildComponentChips();
				RefreshActiveTab();
			}
		}
		else
		{
#if !WITH_EDITOR
			CloseDebugSuiteWindow(true);
#endif
		}
	}
	RebuildHudRows();
}

void SQuickWatchOverlay::SelectActorExternal(AActor* NewActor)
{
	if (IsValid(NewActor))
	{
		SelectedActor = NewActor;
		DrillPath.Reset();
		EditingFullPath.Empty();
		if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
		{
			Sub->SetFocusedCalloutActorInternal(NewActor);
		}
		RebuildComponentChips();
		RefreshActiveTab();
	}
}

EVisibility SQuickWatchOverlay::GetHudVisibility() const
{
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub || !Sub->IsOverlayVisible())
	{
		return EVisibility::Collapsed;
	}
	return Sub->IsMenuOpen() ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible;
}

EVisibility SQuickWatchOverlay::GetMenuVisibility() const
{
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	return (Sub && Sub->IsMenuOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
}

FText SQuickWatchOverlay::GetSelectedActorText() const
{
	if (AActor* Actor = SelectedActor.Get())
	{
		return FText::FromString(FString::Printf(TEXT("Target: %s"), *Actor->GetActorNameOrLabel()));
	}
	return FText::FromString(TEXT("Target: <None>"));
}

FText SQuickWatchOverlay::GetBreadcrumbText() const
{
	FString Path = SelectedActor.IsValid() ? SelectedActor->GetActorNameOrLabel() : TEXT("Target");
	for (const FString& Seg : DrillPath)
	{
		Path += TEXT("  >  ") + Seg;
	}
	return FText::FromString(Path);
}

FString SQuickWatchOverlay::BuildFullPath(const FString& LeafName) const
{
	if (DrillPath.Num() == 0)
	{
		return LeafName;
	}
	return FString::Join(DrillPath, TEXT(".")) + TEXT(".") + LeafName;
}

void SQuickWatchOverlay::SelectPlayerPawn()
{
	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	UWorld* World = Sub ? Sub->GetWorld() : nullptr;
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		SelectedActor = Pawn;
		DrillPath.Reset();
		EditingFullPath.Empty();
		RebuildComponentChips();
		RefreshActiveTab();
	}
}

void SQuickWatchOverlay::SetStatusMessage(const FString& Msg)
{
	StatusMessage = Msg;
	StatusMessageTime = FPlatformTime::Seconds();
}

// ============================================================================
// Top-Left Grouped Pinned HUD (15 Hz Throttled + Cached FText)
// ============================================================================

void SQuickWatchOverlay::RebuildHudRows()
{
	if (!HudRowsBox.IsValid())
	{
		return;
	}
	HudRowsBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	const auto& WatchedProps = Sub->GetWatchedProperties();
	const auto& CustomGetters = Sub->GetCustomGetters();
	const auto& ManualVals = Sub->GetManualValues();

	if (WatchedProps.Num() == 0 && CustomGetters.Num() == 0 && ManualVals.Num() == 0)
	{
		HudRowsBox->AddSlot()
		.AutoHeight()
		.Padding(4.f, 2.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Press F7 to pin HUD values or float 3D Callouts on actors")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextSecondary)
		];
		return;
	}

	TArray<FString> Categories;
	auto AddCat = [&Categories](const FString& Cat)
	{
		const FString Clean = Cat.IsEmpty() ? TEXT("General") : Cat;
		Categories.AddUnique(Clean);
	};

	for (const auto& E : WatchedProps) AddCat(E.Category);
	for (const auto& G : CustomGetters) AddCat(G.Category);
	for (const auto& M : ManualVals) AddCat(M.Value.Category);

	const bool bShowCategoryHeaders = (Categories.Num() > 1);
	int32 RowIndex = 0;

	for (const FString& Cat : Categories)
	{
		if (bShowCategoryHeaders)
		{
			HudRowsBox->AddSlot()
			.AutoHeight()
			.Padding(4.f, 6.f, 4.f, 2.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Cat.ToUpper()))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
				.ColorAndOpacity(QuickWatchTheme::AccentAmber)
			];
		}

		// 1. Watched Properties
		for (int32 i = 0; i < WatchedProps.Num(); ++i)
		{
			const FWatchedPropertyEntry& Entry = WatchedProps[i];
			const FString EntryCat = Entry.Category.IsEmpty() ? TEXT("General") : Entry.Category;
			if (EntryCat != Cat) continue;

			TWeakObjectPtr<UObject> TargetWeak = Entry.TargetObject;
			FName PropName = Entry.PropertyName;
			const FSlateBrush* RowBg = (RowIndex++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			HudRowsBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth(135.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Entry.DisplayLabel))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
							.ColorAndOpacity(QuickWatchTheme::TextSecondary)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.Padding(12.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.Text_Lambda([this, i]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetWatchedProperties();
								if (List.IsValidIndex(i))
								{
									const FWatchedPropertyEntry& E = List[i];
									const double Now = FPlatformTime::Seconds();

									if (!E.bInitialized || (!S->IsFrozen() && Now >= E.NextSampleTime))
									{
										const FString Val = QuickWatchReflection::ReadValueBySegments(E.TargetObject.Get(), E.PathSegments);
										if (!E.bInitialized || Val != E.LastValue)
										{
											if (E.bInitialized)
											{
												E.LastChangedTime = Now;
											}
											E.LastValue = Val;
											E.CachedDisplayText = FText::FromString(Val);
										}
										E.NextSampleTime = Now + S->GetSampleInterval();
										E.bInitialized = true;

										if (S->IsShowingStats())
										{
											double NumVal = 0.0;
											if (QuickWatchReflection::TryExtractLeadingNumber(Val, NumVal))
											{
												E.Stats.Record(NumVal);
											}
										}
									}

									if (S->IsShowingStats() && E.Stats.bHasStats)
									{
										return FText::FromString(FString::Printf(TEXT("%s   [%.1f .. %.1f]"), *E.LastValue, E.Stats.MinValue, E.Stats.MaxValue));
									}
									return E.CachedDisplayText;
								}
							}
							return FText::GetEmpty();
						})
						.ColorAndOpacity_Lambda([this, i]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetWatchedProperties();
								if (List.IsValidIndex(i))
								{
									const FWatchedPropertyEntry& E = List[i];
									if (!E.TargetObject.IsValid()) return FSlateColor(QuickWatchTheme::DangerRed);
									if (!S->IsFrozen() && FPlatformTime::Seconds() - E.LastChangedTime < 0.65) return FSlateColor(QuickWatchTheme::AccentGreen);
									if (E.LastValue.Equals(TEXT("True"), ESearchCase::IgnoreCase)) return FSlateColor(QuickWatchTheme::AccentGreen);
									if (E.LastValue.Equals(TEXT("False"), ESearchCase::IgnoreCase) || E.LastValue.StartsWith(TEXT("<"))) return FSlateColor(QuickWatchTheme::DangerRed);
								}
							}
							return FSlateColor(QuickWatchTheme::TextPrimary);
						})
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity(QuickWatchTheme::BtnDanger)
						.Visibility_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return (S && S->IsMenuOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
						})
						.OnClicked_Lambda([this, TargetWeak, PropName]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->RemovePropertyWatchInternal(TargetWeak.Get(), PropName);
								RebuildPropertyList();
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("x")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
			];
		}

		// 2. Custom C++ Lambda Getters
		for (int32 i = 0; i < CustomGetters.Num(); ++i)
		{
			const FWatchedCustomGetterEntry& Getter = CustomGetters[i];
			const FString EntryCat = Getter.Category.IsEmpty() ? TEXT("General") : Getter.Category;
			if (EntryCat != Cat) continue;

			FName GetterKey = Getter.Key;
			const FSlateBrush* RowBg = (RowIndex++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			HudRowsBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth(135.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Getter.DisplayLabel))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
							.ColorAndOpacity(QuickWatchTheme::AccentCyan)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.Padding(12.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.Text_Lambda([this, i]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetCustomGetters();
								if (List.IsValidIndex(i))
								{
									const FWatchedCustomGetterEntry& G = List[i];
									const double Now = FPlatformTime::Seconds();

									if (G.Getter && (!G.bInitialized || (!S->IsFrozen() && Now >= G.NextSampleTime)))
									{
										const FString Val = G.Getter();
										if (!G.bInitialized || Val != G.LastValue)
										{
											if (G.bInitialized)
											{
												G.LastChangedTime = Now;
											}
											G.LastValue = Val;
											G.CachedDisplayText = FText::FromString(Val);
										}
										G.NextSampleTime = Now + S->GetSampleInterval();
										G.bInitialized = true;

										if (S->IsShowingStats())
										{
											double NumVal = 0.0;
											if (QuickWatchReflection::TryExtractLeadingNumber(Val, NumVal))
											{
												G.Stats.Record(NumVal);
											}
										}
									}

									if (S->IsShowingStats() && G.Stats.bHasStats)
									{
										return FText::FromString(FString::Printf(TEXT("%s   [%.1f .. %.1f]"), *G.LastValue, G.Stats.MinValue, G.Stats.MaxValue));
									}
									return G.CachedDisplayText;
								}
							}
							return FText::GetEmpty();
						})
						.ColorAndOpacity_Lambda([this, i]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetCustomGetters();
								if (List.IsValidIndex(i))
								{
									const FWatchedCustomGetterEntry& G = List[i];
									if (!S->IsFrozen() && FPlatformTime::Seconds() - G.LastChangedTime < 0.65)
									{
										return FSlateColor(QuickWatchTheme::AccentGreen);
									}
								}
							}
							return FSlateColor(QuickWatchTheme::TextPrimary);
						})
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity(QuickWatchTheme::BtnDanger)
						.Visibility_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return (S && S->IsMenuOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
						})
						.OnClicked_Lambda([this, GetterKey]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->UnregisterCustomGetter(GetterKey);
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("x")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
			];
		}

		// 3. Manual Ad-Hoc Key/Values
		for (const TPair<FName, FWatchedManualEntry>& Pair : ManualVals)
		{
			const FString EntryCat = Pair.Value.Category.IsEmpty() ? TEXT("General") : Pair.Value.Category;
			if (EntryCat != Cat) continue;

			FName Key = Pair.Key;
			const FSlateBrush* RowBg = (RowIndex++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			HudRowsBox->AddSlot()
			.AutoHeight()
			.Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.MinDesiredWidth(135.f)
						[
							SNew(STextBlock)
							.Text(FText::FromName(Key))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
							.ColorAndOpacity(QuickWatchTheme::AccentAmber)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					.Padding(12.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.Text_Lambda([this, Key]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (const FWatchedManualEntry* Entry = S->GetManualValues().Find(Key))
								{
									return Entry->CachedDisplayText;
								}
							}
							return FText::GetEmpty();
						})
						.ColorAndOpacity_Lambda([this, Key]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (const FWatchedManualEntry* Entry = S->GetManualValues().Find(Key))
								{
									if (!S->IsFrozen() && FPlatformTime::Seconds() - Entry->LastChangedTime < 0.65)
									{
										return FSlateColor(QuickWatchTheme::AccentGreen);
									}
									return FSlateColor(Entry->Color);
								}
							}
							return FSlateColor(QuickWatchTheme::TextPrimary);
						})
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity(QuickWatchTheme::BtnDanger)
						.Visibility_Lambda([this]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return (S && S->IsMenuOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
						})
						.OnClicked_Lambda([this, Key]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->RemoveManualValueInternal(Key);
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("x")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
			];
		}
	}
}

// ============================================================================
// Actor Picker, Component Chips & Inspector
// ============================================================================

void SQuickWatchOverlay::RebuildActorList()
{
	if (!ActorListScrollBox.IsValid()) return;
	ActorListScrollBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	UWorld* World = Sub ? Sub->GetWorld() : nullptr;
	if (!World) return;

	int32 Shown = 0;
	for (TActorIterator<AActor> It(World); It && Shown < 80; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor)) continue;

		const FString Label = Actor->GetActorNameOrLabel();
		const FString ClassName = Actor->GetClass()->GetName();

		if (!ActorSearchFilter.IsEmpty() &&
		    !Label.Contains(ActorSearchFilter, ESearchCase::IgnoreCase) &&
		    !ClassName.Contains(ActorSearchFilter, ESearchCase::IgnoreCase))
		{
			continue;
		}

		TWeakObjectPtr<AActor> WeakActor = Actor;
		const bool bIsSelected = (SelectedActor.Get() == Actor);

		ActorListScrollBox->AddSlot()
		.Padding(0.f, 1.f)
		[
			SNew(SButton)
			.ButtonStyle(&NeutralBtnStyle)
			.ButtonColorAndOpacity(bIsSelected ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault)
			.OnClicked_Lambda([this, WeakActor]()
			{
				if (AActor* Picked = WeakActor.Get())
				{
					bShowActorPicker = false;
					SelectActorExternal(Picked);
					SetStatusMessage(FString::Printf(TEXT("Selected: %s"), *Picked->GetActorNameOrLabel()));
				}
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.ToolTipText(FText::FromString(Label))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Clipping(EWidgetClipping::ClipToBounds)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox)
					.MaxDesiredWidth(160.f)
					.Clipping(EWidgetClipping::ClipToBounds)
					[
						SNew(STextBlock)
						.Text(FText::FromString(ClassName))
						.ToolTipText(FText::FromString(ClassName))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextMuted)
					]
				]
			]
		];
		++Shown;
	}
}

void SQuickWatchOverlay::RebuildComponentChips()
{
	if (!ComponentsWrapBox.IsValid()) return;
	ComponentsWrapBox->ClearChildren();

	AActor* Actor = SelectedActor.Get();
	if (!IsValid(Actor)) return;

	const bool bIsRoot = (DrillPath.Num() == 0);
	ComponentsWrapBox->AddSlot()
	[
		MakeColorButton(TEXT("Actor (Self)"), bIsRoot ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
		{
			DrillPath.Reset();
			EditingFullPath.Empty();
			RebuildComponentChips();
			RebuildPropertyList();
			return FReply::Handled();
		}))
	];

	for (UActorComponent* Comp : Actor->GetComponents())
	{
		if (!IsValid(Comp)) continue;

		const FString CompName = Comp->GetName();
		const bool bIsActive = (DrillPath.Num() > 0 && DrillPath[0].Equals(CompName, ESearchCase::IgnoreCase));

		ComponentsWrapBox->AddSlot()
		[
			MakeColorButton(CompName, bIsActive ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this, CompName]()
			{
				DrillPath.Reset();
				DrillPath.Add(CompName);
				EditingFullPath.Empty();
				RebuildComponentChips();
				RebuildPropertyList();
				return FReply::Handled();
			}))
		];
	}
}

void SQuickWatchOverlay::AddInspectorSectionHeader(const FString& Title, const FLinearColor& Color)
{
	PropertyScrollBox->AddSlot()
	.Padding(0.f, 8.f, 0.f, 4.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Title))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
		.ColorAndOpacity(Color)
	];
}

void SQuickWatchOverlay::AddInspectorRow(
	const FString& LeafName,
	const FString& TypeTag,
	const FString& DefaultCategory,
	bool bCanDrillIn,
	bool bIsBool,
	bool bCanInlineEdit,
	int32 RowIdx)
{
	AActor* RootActor = SelectedActor.Get();
	if (!IsValid(RootActor)) return;

	const FString FullPath = BuildFullPath(LeafName);
	const FName PathFName(*FullPath);
	TArray<FString> ParsedSegments;
	QuickWatchReflection::ParsePathSegments(PathFName, ParsedSegments);

	TWeakObjectPtr<UObject> WeakRoot = RootActor;
	const FSlateBrush* RowBg = (RowIdx % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();
	const bool bIsEditingThis = (EditingFullPath == FullPath);
	const FString EditCacheKey = FString::Printf(TEXT("%u:%s"), RootActor->GetUniqueID(), *FullPath);
	const bool bCanDumpRecursive = bCanDrillIn
		|| TypeTag.StartsWith(TEXT("TArray"))
		|| TypeTag.StartsWith(TEXT("TMap"))
		|| TypeTag.StartsWith(TEXT("TSet"));

	// Shared 10 Hz sampler + 1-second live change highlight state (zero-flicker)
	struct FRowLiveState
	{
		double NextSample = 0.0;
		double LastChangedTime = -10.0;
		FString LastRawValue;
		FText CachedText;
		bool bInitialized = false;
	};
	TSharedRef<FRowLiveState> LiveState = MakeShared<FRowLiveState>();

	TSharedRef<SVerticalBox> RowBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)

			// Name + Type
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(155.f)
				.Clipping(EWidgetClipping::ClipToBounds)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(LeafName))
						.ToolTipText(FText::FromString(FullPath))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TypeTag))
						.ToolTipText(FText::FromString(TypeTag))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextMuted)
					]
				]
			]

			// Throttled Live Value Preview (~10 Hz) with 1-second change flash
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			.Padding(6.f, 0.f)
			[
				SNew(STextBlock)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Clipping(EWidgetClipping::ClipToBounds)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity_Lambda([LiveState]()
				{
					const double Elapsed = FPlatformTime::Seconds() - LiveState->LastChangedTime;
					const float FlashAlpha = FMath::Clamp(1.0f - static_cast<float>(Elapsed), 0.0f, 1.0f);
					return FSlateColor(FMath::Lerp(QuickWatchTheme::TextSecondary, QuickWatchTheme::AccentGreen, FlashAlpha));
				})
				.Text_Lambda([WeakRoot, Segments = MoveTemp(ParsedSegments), LiveState]()
				{
					const double Now = FPlatformTime::Seconds();
					if (Now >= LiveState->NextSample)
					{
						FString Val = QuickWatchReflection::ReadValueBySegments(WeakRoot.Get(), Segments);
						if (LiveState->bInitialized && Val != LiveState->LastRawValue)
						{
							LiveState->LastChangedTime = Now;
						}
						LiveState->LastRawValue = Val;
						LiveState->bInitialized = true;
						if (Val.Len() > 28) Val = Val.Left(25) + TEXT("...");
						LiveState->CachedText = FText::FromString(Val);
						LiveState->NextSample = Now + 0.1;
					}
					return LiveState->CachedText;
				})
			]

			// Restore Initial Value Button (shown only after live Edit/Flip)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Restore original value captured before live editing")))
				.ButtonColorAndOpacity(QuickWatchTheme::BtnDanger)
				.Visibility_Lambda([this, EditCacheKey]() { return InitialPropertyValues.Contains(EditCacheKey) ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([this, WeakRoot, PathFName, LeafName, EditCacheKey]()
				{
					if (const FString* OrigVal = InitialPropertyValues.Find(EditCacheKey))
					{
						FString Err;
						const FString SavedOrig = *OrigVal;
						if (QuickWatchReflection::WriteValue(WeakRoot.Get(), PathFName, SavedOrig, Err))
						{
							InitialPropertyValues.Remove(EditCacheKey);
							SetStatusMessage(FString::Printf(TEXT("Restored %s = %s"), *LeafName, *SavedOrig));
						}
						else
						{
							SetStatusMessage(FString::Printf(TEXT("Restore failed: %s"), *Err));
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Reset")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]

			// Bool Quick Toggle
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Toggle this boolean true/false right now")))
				.ButtonColorAndOpacity(QuickWatchTheme::BtnAmber)
				.Visibility(bIsBool ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked_Lambda([this, WeakRoot, PathFName, LeafName, EditCacheKey]()
				{
					if (!InitialPropertyValues.Contains(EditCacheKey))
					{
						InitialPropertyValues.Add(EditCacheKey, QuickWatchReflection::ReadValue(WeakRoot.Get(), PathFName));
					}
					if (QuickWatchReflection::ToggleBoolValue(WeakRoot.Get(), PathFName))
					{
						SetStatusMessage(FString::Printf(TEXT("Toggled %s (click Reset to restore)"), *LeafName));
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Flip")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]

			// Live Edit Button (numbers / enums / strings)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Change this value live while the game is running")))
				.ButtonColorAndOpacity(bIsEditingThis ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault)
				.Visibility((!bIsBool && bCanInlineEdit) ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked_Lambda([this, FullPath]()
				{
					EditingFullPath = (EditingFullPath == FullPath) ? FString() : FullPath;
					RebuildPropertyList();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Edit")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]

			// Recursive Dump Button (Structs, Objects, TArrays, TMaps, TSets)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Recursively dump nested fields (up to depth 4) to Output Log & Clipboard")))
				.ButtonColorAndOpacity(QuickWatchTheme::BtnDefault)
				.Visibility(bCanDumpRecursive ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked_Lambda([this, WeakRoot, FullPath, LeafName]()
				{
					const FString DumpText = QuickWatchReflection::DumpPropertyRecursive(WeakRoot.Get(), FullPath, 4);
					UE_LOG(LogTemp, Display, TEXT("\n%s"), *DumpText);
					FPlatformApplicationMisc::ClipboardCopy(*DumpText);
					SetStatusMessage(FString::Printf(TEXT("Dumped %s to Output Log & Clipboard"), *LeafName));
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Dump")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::AccentCyan)
				]
			]

			// Drill-In '>' Button (Objects & Structs)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Open inside this object or struct to inspect its fields")))
				.ButtonColorAndOpacity(QuickWatchTheme::BtnDefault)
				.Visibility(bCanDrillIn ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked_Lambda([this, LeafName]()
				{
					DrillPath.Add(LeafName);
					EditingFullPath.Empty();
					RebuildComponentChips();
					RebuildPropertyList();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT(">")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(QuickWatchTheme::AccentAmber)
				]
			]

			// Pin to Top-Left HUD
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Pin this live value to the on-screen HUD & Watch tab")))
				.ButtonColorAndOpacity_Lambda([this, WeakRoot, PathFName]()
				{
					const UQuickWatchSubsystem* S = WeakSubsystem.Get();
					return FSlateColor((S && S->IsPropertyWatched(WeakRoot.Get(), PathFName)) ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault);
				})
				.OnClicked_Lambda([this, WeakRoot, PathFName, FullPath, DefaultCategory]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						if (S->IsPropertyWatched(WeakRoot.Get(), PathFName))
						{
							S->RemovePropertyWatchInternal(WeakRoot.Get(), PathFName);
						}
						else
						{
							S->AddPropertyWatchInternal(WeakRoot.Get(), PathFName, QuickWatchReflection::MakeShortDisplayLabel(FullPath), DefaultCategory);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this, WeakRoot, PathFName]()
					{
						const UQuickWatchSubsystem* S = WeakSubsystem.Get();
						return FText::FromString((S && S->IsPropertyWatched(WeakRoot.Get(), PathFName)) ? TEXT("Pinned") : TEXT("+ Pin"));
					})
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]

			// World Callout: Float above THIS actor
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Float this value in 3D above THIS actor in the viewport")))
				.ButtonColorAndOpacity_Lambda([this, WeakRoot, PathFName]()
				{
					const UQuickWatchSubsystem* S = WeakSubsystem.Get();
					AActor* Act = Cast<AActor>(WeakRoot.Get());
					return FSlateColor((S && Act && S->IsActorCalloutWatched(Act, PathFName)) ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault);
				})
				.OnClicked_Lambda([this, WeakRoot, PathFName, FullPath]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						if (AActor* Act = Cast<AActor>(WeakRoot.Get()))
						{
							if (S->IsActorCalloutWatched(Act, PathFName))
							{
								S->RemoveActorCalloutInternal(Act, PathFName);
							}
							else
							{
								S->AddActorCalloutInternal(Act, PathFName, QuickWatchReflection::MakeShortDisplayLabel(FullPath));
								S->SetFocusedCalloutActorInternal(Act);
							}
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("3D")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]

			// World Callout: Float above ALL actors of this class
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Float this value in 3D above ALL actors of this class")))
				.ButtonColorAndOpacity_Lambda([this, WeakRoot, PathFName]()
				{
					const UQuickWatchSubsystem* S = WeakSubsystem.Get();
					UClass* Cls = WeakRoot.IsValid() ? WeakRoot->GetClass() : nullptr;
					return FSlateColor((S && Cls && S->IsClassCalloutWatched(Cls, PathFName)) ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault);
				})
				.OnClicked_Lambda([this, WeakRoot, PathFName, FullPath]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						if (AActor* Act = Cast<AActor>(WeakRoot.Get()))
						{
							UClass* Cls = Act->GetClass();
							if (S->IsClassCalloutWatched(Cls, PathFName))
							{
								S->RemoveClassCalloutInternal(Cls, PathFName);
							}
							else
							{
								S->AddClassCalloutInternal(Cls, PathFName, QuickWatchReflection::MakeShortDisplayLabel(FullPath));
								S->SetFocusedCalloutActorInternal(Act);
							}
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("All")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]
		];

	// Only construct SEditableTextBox when actively editing this row
	if (bIsEditingThis)
	{
		RowBox->AddSlot()
		.AutoHeight()
		.Padding(0.f, 5.f, 0.f, 0.f)
		[
			SNew(SEditableTextBox)
			.Text(FText::FromString(QuickWatchReflection::ReadValue(RootActor, PathFName)))
			.HintText(FText::FromString(TEXT("Type new value and press Enter...")))
			.OnTextCommitted_Lambda([this, WeakRoot, PathFName, LeafName, EditCacheKey](const FText& NewText, ETextCommit::Type CommitType)
			{
				if (CommitType == ETextCommit::OnEnter)
				{
					if (!InitialPropertyValues.Contains(EditCacheKey))
					{
						InitialPropertyValues.Add(EditCacheKey, QuickWatchReflection::ReadValue(WeakRoot.Get(), PathFName));
					}
					FString Err;
					if (QuickWatchReflection::WriteValue(WeakRoot.Get(), PathFName, NewText.ToString(), Err))
					{
						SetStatusMessage(FString::Printf(TEXT("Updated %s = %s (click Reset to restore)"), *LeafName, *NewText.ToString()));
						EditingFullPath.Empty();
						RebuildPropertyList();
					}
					else
					{
						SetStatusMessage(FString::Printf(TEXT("Edit failed: %s"), *Err));
					}
				}
			})
		];
	}

	PropertyScrollBox->AddSlot()
	.Padding(0.f, 1.f)
	[
		SNew(SBorder)
		.BorderImage(RowBg)
		.Padding(FMargin(8.f, 5.f))
		[
			RowBox
		]
	];
}

void SQuickWatchOverlay::RebuildPropertyList()
{
	if (!PropertyScrollBox.IsValid()) return;
	PropertyScrollBox->ClearChildren();

	AActor* RootActor = SelectedActor.Get();
	if (!IsValid(RootActor)) return;

	UObject* InspectedObj = nullptr;
	const UStruct* InspectedStruct = nullptr;
	const void* InspectedContainer = nullptr;

	if (!QuickWatchReflection::ResolvePathContainer(RootActor, DrillPath, InspectedObj, InspectedStruct, InspectedContainer) || !InspectedStruct)
	{
		PropertyScrollBox->AddSlot()
		.Padding(8.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Target object is currently <None> or invalid.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			.ColorAndOpacity(QuickWatchTheme::DangerRed)
		];
		return;
	}

	int32 RowIdx = 0;

	// 1. Built-in Telemetry (Actor + Perf)
	if (Cast<AActor>(InspectedObj))
	{
		const TArray<TPair<FString, FString>> Builtins = {
			{ TEXT("Speed"),    TEXT("Movement") },
			{ TEXT("Speed3D"),  TEXT("Movement") },
			{ TEXT("Velocity"), TEXT("Movement") },
			{ TEXT("Location"), TEXT("Transform") },
			{ TEXT("Rotation"), TEXT("Transform") },
			{ TEXT("FPS"),      TEXT("Perf") },
			{ TEXT("FrameMS"),  TEXT("Perf") }
		};

		bool bHeaderAdded = false;
		for (const auto& Item : Builtins)
		{
			if (!PropertySearchFilter.IsEmpty() && !Item.Key.Contains(PropertySearchFilter, ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (!bHeaderAdded)
			{
				AddInspectorSectionHeader(TEXT("LIVE TELEMETRY"), QuickWatchTheme::AccentCyan);
				bHeaderAdded = true;
			}
			AddInspectorRow(Item.Key, TEXT("telemetry"), Item.Value, false, false, false, RowIdx++);
		}
	}

	// 2. Gather Reflected Properties + Featured QuickWatch Category Properties
	TArray<const FProperty*> FeaturedProps;
	TArray<const FProperty*> CustomProps;
	TArray<const FProperty*> EngineProps;
	TSet<FName> SeenNames;

	if (const UClass* Cls = Cast<UClass>(InspectedStruct))
	{
		for (const UClass* Cur = Cls; Cur; Cur = Cur->GetSuperClass())
		{
			const bool bIsEngine = QuickWatchReflection::IsEngineBasePackage(Cur);
			if (bIsEngine && !bShowEngineProps)
			{
				break;
			}

			for (TFieldIterator<FProperty> It(Cur, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				const FProperty* Prop = *It;
				if (QuickWatchReflection::ShouldSkipInternalProperty(Prop) || SeenNames.Contains(Prop->GetFName()))
				{
					continue;
				}
				if (bBlueprintOnlyProps && !QuickWatchReflection::IsBlueprintProperty(Prop))
				{
					continue;
				}
				if (!PropertySearchFilter.IsEmpty() && !Prop->GetName().Contains(PropertySearchFilter, ESearchCase::IgnoreCase))
				{
					continue;
				}

				SeenNames.Add(Prop->GetFName());
				if (QuickWatchReflection::IsQuickWatchFeatured(Prop))
				{
					FeaturedProps.Add(Prop);
				}
				else if (bIsEngine)
				{
					EngineProps.Add(Prop);
				}
				else
				{
					CustomProps.Add(Prop);
				}
			}
		}
	}
	else
	{
		for (TFieldIterator<FProperty> It(InspectedStruct); It; ++It)
		{
			const FProperty* Prop = *It;
			if (!Prop || SeenNames.Contains(Prop->GetFName())) continue;
			if (!PropertySearchFilter.IsEmpty() && !Prop->GetName().Contains(PropertySearchFilter, ESearchCase::IgnoreCase)) continue;
			SeenNames.Add(Prop->GetFName());
			CustomProps.Add(Prop);
		}
	}

	auto PopulateProps = [this, &RowIdx](const FString& Header, const FLinearColor& HeaderColor, const TArray<const FProperty*>& Props)
	{
		if (Props.Num() == 0) return;
		AddInspectorSectionHeader(Header, HeaderColor);
		for (const FProperty* Prop : Props)
		{
			const bool bCanDrill = (CastField<FObjectPropertyBase>(Prop) != nullptr) || (CastField<FStructProperty>(Prop) != nullptr);
			const bool bIsBool = (CastField<FBoolProperty>(Prop) != nullptr);
			const bool bEditable = QuickWatchReflection::CanEditProperty(Prop);
			FString Cat = QuickWatchReflection::GetPropertyCategory(Prop);
			if (Cat.IsEmpty()) Cat = TEXT("General");
			AddInspectorRow(Prop->GetName(), QuickWatchReflection::GetFriendlyPropertyType(Prop), Cat, bCanDrill, bIsBool, bEditable, RowIdx++);
		}
	};

	PopulateProps(TEXT("FEATURED (QuickWatch Category / QW_)"), QuickWatchTheme::AccentAmber, FeaturedProps);
	PopulateProps(TEXT("VARIABLES"), QuickWatchTheme::AccentCyan, CustomProps);

	// 3. Auto-Discovered Pure Getter Functions
	if (IsValid(InspectedObj))
	{
		TArray<UFunction*> Getters;
		TSet<FName> SeenGetters;
		for (const UClass* Cur = InspectedObj->GetClass(); Cur; Cur = Cur->GetSuperClass())
		{
			const bool bIsEngine = QuickWatchReflection::IsEngineBasePackage(Cur);
			if (bIsEngine && !bShowEngineProps) break;

			for (TFieldIterator<UFunction> It(Cur, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				UFunction* Fn = *It;
				if (!QuickWatchReflection::IsSafeZeroParamGetter(Fn)) continue;
				if (SeenGetters.Contains(Fn->GetFName())) continue;
				if (!QuickWatchReflection::IsQuickWatchFeatured(Fn) && bIsEngine) continue;
				if (!PropertySearchFilter.IsEmpty() && !Fn->GetName().Contains(PropertySearchFilter, ESearchCase::IgnoreCase)) continue;

				SeenGetters.Add(Fn->GetFName());
				Getters.Add(Fn);
			}
		}

		if (Getters.Num() > 0)
		{
			AddInspectorSectionHeader(TEXT("OUTPUT FUNCTIONS (LIVE VALUES)"), QuickWatchTheme::AccentGreen);
			for (UFunction* Fn : Getters)
			{
				AddInspectorRow(Fn->GetName(), TEXT("output fn"), TEXT("Computed"), false, false, false, RowIdx++);
			}
		}
	}

	if (bShowEngineProps)
	{
		PopulateProps(TEXT("ENGINE PROPERTIES"), QuickWatchTheme::TextMuted, EngineProps);
	}
}

// ============================================================================
// Actions Tab (Registered C++/BP Actions + Auto-Discovered Actor Actions)
// ============================================================================

void SQuickWatchOverlay::RebuildActionsList()
{
	if (!ActionsScrollBox.IsValid()) return;
	ActionsScrollBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub) return;

	int32 TotalButtons = 0;

	// 1. Explicitly Registered C++ / Blueprint Actions
	const auto& RegActions = Sub->GetRegisteredActions();
	if (RegActions.Num() > 0)
	{
		ActionsScrollBox->AddSlot()
		.Padding(0.f, 4.f, 0.f, 4.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("REGISTERED DEBUG ACTIONS")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(QuickWatchTheme::AccentCyan)
		];

		for (int32 i = 0; i < RegActions.Num(); ++i)
		{
			const FQuickWatchActionEntry& Act = RegActions[i];
			const FSlateBrush* RowBg = (TotalButtons++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();
			FString Label = Act.DisplayLabel;

			ActionsScrollBox->AddSlot()
			.Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Label))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Act.Category))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(QuickWatchTheme::TextMuted)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeColorButton(TEXT("Run"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this, i, Label]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetRegisteredActions();
								if (List.IsValidIndex(i) && List[i].Callback)
								{
									List[i].Callback();
									SetStatusMessage(FString::Printf(TEXT("Executed: %s"), *Label));
								}
							}
							return FReply::Handled();
						}))
					]
				]
			];
		}
	}

	// 2. Auto-Discovered Zero-Param Functions on Selected Actor & Components
	if (AActor* Actor = SelectedActor.Get())
	{
		TArray<UObject*> Targets;
		Targets.Add(Actor);
		for (UActorComponent* Comp : Actor->GetComponents())
		{
			if (IsValid(Comp)) Targets.Add(Comp);
		}

		bool bHeaderAdded = false;
		for (UObject* Obj : Targets)
		{
			TSet<FName> SeenActions;
			for (UClass* Cur = Obj->GetClass(); Cur && !QuickWatchReflection::IsEngineBasePackage(Cur); Cur = Cur->GetSuperClass())
			{
				for (TFieldIterator<UFunction> It(Cur, EFieldIteratorFlags::ExcludeSuper); It; ++It)
				{
					UFunction* Fn = *It;
					if (!IsValid(Fn) || Fn->NumParms != 0) continue;
					if (Fn->HasAnyFunctionFlags(FUNC_Static | FUNC_Delegate | FUNC_MulticastDelegate | FUNC_UbergraphFunction | FUNC_EditorOnly)) continue;
					if (!Fn->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_Exec)) continue;
					if (SeenActions.Contains(Fn->GetFName())) continue;

					const bool bFeatured = QuickWatchReflection::IsQuickWatchFeatured(Fn);
					if (!bFeatured && !bShowAllCallableActions) continue;

					SeenActions.Add(Fn->GetFName());

					if (!bHeaderAdded)
					{
						ActionsScrollBox->AddSlot()
						.Padding(0.f, 10.f, 0.f, 4.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("ACTIONS ON %s"), *Actor->GetActorNameOrLabel().ToUpper())))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::AccentAmber)
						];
						bHeaderAdded = true;
					}

					TWeakObjectPtr<UObject> WeakObj = Obj;
					TWeakObjectPtr<UFunction> WeakFn = Fn;
					FString FnName = Fn->GetName();
					FString OwnerName = (Obj == Actor) ? TEXT("Actor") : Obj->GetName();
					const FSlateBrush* RowBg = (TotalButtons++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

					ActionsScrollBox->AddSlot()
					.Padding(0.f, 1.f)
					[
						SNew(SBorder)
						.BorderImage(RowBg)
						.Padding(FMargin(8.f, 5.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(FnName))
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
									.ColorAndOpacity(QuickWatchTheme::TextPrimary)
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock)
									.Text(FText::FromString(OwnerName))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
									.ColorAndOpacity(QuickWatchTheme::TextMuted)
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								MakeColorButton(TEXT("Run"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this, WeakObj, WeakFn, FnName]()
								{
									if (QuickWatchReflection::ExecuteZeroParamFunction(WeakObj.Get(), WeakFn.Get()))
									{
										SetStatusMessage(FString::Printf(TEXT("Executed: %s"), *FnName));
									}
									return FReply::Handled();
								}))
							]
						]
					];
				}
			}
		}
	}

	if (TotalButtons == 0)
	{
		ActionsScrollBox->AddSlot()
		.Padding(8.f, 12.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No QuickWatch actions found yet.\nTip: Add any 0-parameter Blueprint Event/Function in Category 'QuickWatch', prefix it with 'QW_', call QUICK_WATCH_ACTION in C++, or enable 'All BP Fns: ON'.")))
			.AutoWrapText(true)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
	}
}

// ============================================================================
// Presets Tab (HUD Pins + 3D Callouts Save / Load / Auto-Load / Delete)
// ============================================================================

void SQuickWatchOverlay::RebuildPresetsList()
{
	if (!PresetsScrollBox.IsValid()) return;
	PresetsScrollBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub) return;

	const FQuickWatchPresetStore& Store = Sub->GetPresetStore();
	if (Store.Presets.Num() == 0)
	{
		PresetsScrollBox->AddSlot()
		.Padding(8.f, 12.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No presets saved yet. Pin HUD variables or 3D Callouts in Inspect, type a name above, and click 'Save Preset'.")))
			.AutoWrapText(true)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
		return;
	}

	int32 RowIdx = 0;
	for (const TPair<FString, FQuickWatchPresetData>& Pair : Store.Presets)
	{
		const FString Name = Pair.Key;
		const int32 HudCount = Pair.Value.HudItems.Num();
		const int32 CalloutCount = Pair.Value.CalloutItems.Num();
		const bool bIsAuto = (Store.AutoLoadPreset == Name);
		const FSlateBrush* RowBg = (RowIdx++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

		PresetsScrollBox->AddSlot()
		.Padding(0.f, 2.f)
		[
			SNew(SBorder)
			.BorderImage(RowBg)
			.Padding(FMargin(10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(bIsAuto ? FString::Printf(TEXT("%s  [Auto-Load]"), *Name) : Name))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(bIsAuto ? QuickWatchTheme::AccentAmber : QuickWatchTheme::TextPrimary)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%d HUD  |  %d 3D Callouts"), HudCount, CalloutCount)))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextMuted)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
				[
					MakeColorButton(TEXT("Load"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this, Name]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							S->LoadPreset(Name);
							SetStatusMessage(FString::Printf(TEXT("Loaded preset '%s'"), *Name));
							RebuildPropertyList();
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
				[
					MakeColorButton(bIsAuto ? TEXT("Auto: ON") : TEXT("Auto"), bIsAuto ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this, Name, bIsAuto]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							S->SetAutoLoadPreset(bIsAuto ? FString() : Name);
							SetStatusMessage(bIsAuto ? TEXT("Auto-Load disabled") : FString::Printf(TEXT("Auto-Load set to '%s'"), *Name));
							RebuildPresetsList();
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
				[
					MakeColorButton(TEXT("Del"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this, Name]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							S->DeletePreset(Name);
							SetStatusMessage(FString::Printf(TEXT("Deleted preset '%s'"), *Name));
							RebuildPresetsList();
						}
						return FReply::Handled();
					}))
				]
			]
		];
	}
}

// ============================================================================
// Button Callbacks
// ============================================================================

FReply SQuickWatchOverlay::OnSelectPlayerClicked()
{
	bShowActorPicker = false;
	SelectPlayerPawn();
	SetStatusMessage(TEXT("Selected local Player Pawn"));
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnAimPickClicked()
{
	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return FReply::Handled();
	}

	const bool bEnable = !Sub->IsAimPickActive();
	bShowActorPicker = false;
	Sub->SetAimPickActive(bEnable);
	SetStatusMessage(bEnable
		? TEXT("Aim Picker active — hover any actor in the viewport and Left-Click (or Enter) to select, Right-Click/Esc to cancel.")
		: TEXT("Aim Picker cancelled."));
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleActorPickerClicked()
{
	bShowActorPicker = !bShowActorPicker;
	if (bShowActorPicker) RebuildActorList();
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnDrillBackClicked()
{
	if (DrillPath.Num() > 0)
	{
		DrillPath.Pop();
		EditingFullPath.Empty();
		RebuildComponentChips();
		RebuildPropertyList();
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleEnginePropsClicked()
{
	bShowEngineProps = !bShowEngineProps;
	RebuildPropertyList();
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleAllActionsClicked()
{
	bShowAllCallableActions = !bShowAllCallableActions;
	RebuildActionsList();
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleHudClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get()) Sub->ToggleVisibleInternal();
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleFreezeClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->ToggleFrozenInternal();
		SetStatusMessage(Sub->IsFrozen() ? TEXT("HUD & Callouts Frozen") : TEXT("HUD & Callouts Live"));
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleStatsClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->ToggleStatsInternal();
		Sub->ResetAllStatsInternal();
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnCopySnapshotClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		const FString Text = Sub->BuildSnapshotText();
		FPlatformApplicationMisc::ClipboardCopy(*Text);
		SetStatusMessage(TEXT("Copied QuickWatch snapshot to clipboard"));
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnClearAllClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->ClearAllInternal();
		SetStatusMessage(TEXT("Cleared all HUD watches & 3D Callouts"));
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnCloseMenuClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get()) Sub->SetMenuOpenInternal(false);
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnSavePresetClicked()
{
	if (!PresetNameTextBox.IsValid()) return FReply::Handled();
	const FString Name = PresetNameTextBox->GetText().ToString().TrimStartAndEnd();
	if (Name.IsEmpty())
	{
		SetStatusMessage(TEXT("Enter a preset name first"));
		return FReply::Handled();
	}

	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		if (Sub->SaveCurrentPreset(Name))
		{
			PresetNameTextBox->SetText(FText::GetEmpty());
			SetStatusMessage(FString::Printf(TEXT("Saved preset '%s'"), *Name));
			RebuildPresetsList();
		}
		else
		{
			SetStatusMessage(TEXT("Pin a HUD watch or 3D Callout before saving a preset"));
		}
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleWorldCalloutsClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->ToggleWorldCalloutsInternal();
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnToggleQuietModeClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->ToggleCalloutQuietModeInternal();
	}
	return FReply::Handled();
}

FReply SQuickWatchOverlay::OnCycleCalloutFocusClicked()
{
	if (UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		Sub->CycleFocusedCalloutActorInternal();
		if (AActor* Focused = Sub->GetFocusedCalloutActor())
		{
			SelectActorExternal(Focused);
			SetStatusMessage(FString::Printf(TEXT("Focused callout: %s"), *Focused->GetActorNameOrLabel()));
		}
	}
	return FReply::Handled();
}

void SQuickWatchOverlay::OnPropertySearchChanged(const FText& NewText)
{
	PropertySearchFilter = NewText.ToString();
	RebuildPropertyList();
}

void SQuickWatchOverlay::OnActorSearchChanged(const FText& NewText)
{
	ActorSearchFilter = NewText.ToString();
	RebuildActorList();
}

#endif