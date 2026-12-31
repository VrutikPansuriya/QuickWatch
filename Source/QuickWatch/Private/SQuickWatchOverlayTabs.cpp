// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "SQuickWatchOverlay.h"

#if !UE_BUILD_SHIPPING

#include "Brushes/SlateColorBrush.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "QuickWatchNetwork.h"
#include "QuickWatchReflection.h"
#include "QuickWatchSession.h"
#include "QuickWatchSubsystem.h"
#include "QuickWatchTheme.h"
#include "SQuickWatchGraphWidget.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace QuickWatchOverlayTabsHelper
{
	static FString OpToString(EQuickWatchCompareOp Op)
	{
		switch (Op)
		{
		case EQuickWatchCompareOp::Less:           return TEXT("<");
		case EQuickWatchCompareOp::LessOrEqual:    return TEXT("<=");
		case EQuickWatchCompareOp::Greater:        return TEXT(">");
		case EQuickWatchCompareOp::GreaterOrEqual: return TEXT(">=");
		case EQuickWatchCompareOp::Equal:          return TEXT("==");
		case EQuickWatchCompareOp::NotEqual:       return TEXT("!=");
		case EQuickWatchCompareOp::Contains:       return TEXT("Contains");
		default:                                   return TEXT("==");
		}
	}

	static EQuickWatchCompareOp NextOp(EQuickWatchCompareOp Op)
	{
		switch (Op)
		{
		case EQuickWatchCompareOp::Less:           return EQuickWatchCompareOp::Greater;
		case EQuickWatchCompareOp::Greater:        return EQuickWatchCompareOp::Equal;
		case EQuickWatchCompareOp::Equal:          return EQuickWatchCompareOp::NotEqual;
		case EQuickWatchCompareOp::NotEqual:       return EQuickWatchCompareOp::Contains;
		case EQuickWatchCompareOp::Contains:       return EQuickWatchCompareOp::LessOrEqual;
		case EQuickWatchCompareOp::LessOrEqual:    return EQuickWatchCompareOp::GreaterOrEqual;
		case EQuickWatchCompareOp::GreaterOrEqual: return EQuickWatchCompareOp::Less;
		default:                                   return EQuickWatchCompareOp::Less;
		}
	}

	static FString EventTypeTag(EQuickWatchTimelineEventType EventType)
	{
		switch (EventType)
		{
		case EQuickWatchTimelineEventType::VariableChange:      return TEXT("VAR");
		case EQuickWatchTimelineEventType::FunctionCall:        return TEXT("FUNC");
		case EQuickWatchTimelineEventType::WatchpointTriggered: return TEXT("ALERT");
		case EQuickWatchTimelineEventType::DeveloperEvent:      return TEXT("DEV");
		case EQuickWatchTimelineEventType::Bookmark:            return TEXT("BOOKMARK");
		case EQuickWatchTimelineEventType::ObjectLifecycle:     return TEXT("LIFE");
		case EQuickWatchTimelineEventType::RpcEvent:            return TEXT("RPC");
		default:                                                return TEXT("EVT");
		}
	}
}

// ============================================================================
// 1. WATCH TAB (Pinned Variables + Live Numeric Graph + Conditional Watchpoints)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildWatchTab()
{
	return SNew(SVerticalBox)

		// Live Numeric Graph Card
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(6.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("LIVE NUMERIC GRAPH")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity(QuickWatchTheme::AccentCyan)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("10s"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (GraphWidget.IsValid()) GraphWidget->SetTimeWindowSeconds(10.0);
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("30s"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (GraphWidget.IsValid()) GraphWidget->SetTimeWindowSeconds(30.0);
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("60s"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (GraphWidget.IsValid()) GraphWidget->SetTimeWindowSeconds(60.0);
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Reset"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								auto& List = S->GetWatchedPropertiesMutable();
								if (List.IsValidIndex(ActiveGraphWatchIndex))
								{
									List[ActiveGraphWatchIndex].GraphSeries.Reset();
									UpdateGraphWidget();
									SetStatusMessage(TEXT("Graph series reset."));
								}
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Copy CSV"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetWatchedProperties();
								if (List.IsValidIndex(ActiveGraphWatchIndex))
								{
									const FString Csv = QuickWatchSession::ExportNumericSeriesToCsv(List[ActiveGraphWatchIndex].DisplayLabel, List[ActiveGraphWatchIndex].GraphSeries);
									FPlatformApplicationMisc::ClipboardCopy(*Csv);
									SetStatusMessage(TEXT("Graph CSV copied to clipboard."));
								}
							}
							return FReply::Handled();
						}))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(120.f)
					[
						SAssignNew(GraphWidget, SQuickWatchGraphWidget)
						.TimeWindowSeconds(30.0)
					]
				]
			]
		]

		// Filter & Watchpoint Creator Bar
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(8.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("ADD CONDITIONAL WATCHPOINT (ON SELECTED TARGET)")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity(QuickWatchTheme::AccentAmber)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bWatchChangedOnly ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault); })
						.OnClicked_Lambda([this]()
						{
							bWatchChangedOnly = !bWatchChangedOnly;
							RebuildWatchTab();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(bWatchChangedOnly ? TEXT("Changed Only: ON") : TEXT("Changed Only: OFF")); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SAssignNew(WatchpointPropTextBox, SEditableTextBox)
						.HintText(FText::FromString(TEXT("Property (e.g. Health)")))
						.OnTextChanged_Lambda([this](const FText& NewText) { WatchpointPropInput = NewText.ToString(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity(QuickWatchTheme::BtnAmber)
						.OnClicked_Lambda([this]()
						{
							WatchpointOp = QuickWatchOverlayTabsHelper::NextOp(WatchpointOp);
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(QuickWatchOverlayTabsHelper::OpToString(WatchpointOp)); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SBox)
						.WidthOverride(90.f)
						[
							SAssignNew(WatchpointValueTextBox, SEditableTextBox)
							.HintText(FText::FromString(TEXT("Value")))
							.OnTextChanged_Lambda([this](const FText& NewText) { WatchpointValueInput = NewText.ToString(); })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeColorButton(TEXT("+ Rule"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this]()
						{
							UQuickWatchSubsystem* S = WeakSubsystem.Get();
							AActor* Act = SelectedActor.Get();
							const FString CleanProp = WatchpointPropInput.TrimStartAndEnd();
							const FString CleanVal = WatchpointValueInput.TrimStartAndEnd();
							if (!S || !Act || CleanProp.IsEmpty() || CleanVal.IsEmpty())
							{
								SetStatusMessage(TEXT("Select a target and enter Property + Value."));
								return FReply::Handled();
							}

							FQuickWatchWatchpointRule Rule;
							Rule.RuleName = FString::Printf(TEXT("%s.%s %s %s"), *Act->GetActorNameOrLabel(), *CleanProp, *QuickWatchOverlayTabsHelper::OpToString(WatchpointOp), *CleanVal);
							Rule.bEnabled = true;
							Rule.bEdgeTriggered = true;
							Rule.CooldownSeconds = 1.0;

							FQuickWatchConditionClause Clause;
							Clause.TargetObject = Act;
							Clause.TargetObjectLabel = Act->GetActorNameOrLabel();
							Clause.PropertyPath = FName(*CleanProp);
							Clause.Operator = WatchpointOp;
							Clause.ThresholdText = CleanVal;
							Rule.Clauses.Add(MoveTemp(Clause));

							S->AddWatchpointRule(MoveTemp(Rule));
							if (WatchpointPropTextBox.IsValid()) WatchpointPropTextBox->SetText(FText::GetEmpty());
							if (WatchpointValueTextBox.IsValid()) WatchpointValueTextBox->SetText(FText::GetEmpty());
							WatchpointPropInput.Empty();
							WatchpointValueInput.Empty();
							RebuildWatchTab();
							SetStatusMessage(TEXT("Conditional watchpoint added."));
							return FReply::Handled();
						}))
					]
				]
			]
		]

		// Scrollable Watch List + Active Watchpoints
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(WatchListScrollBox, SScrollBox)
		];
}

void SQuickWatchOverlay::RebuildWatchTab()
{
	if (!WatchListScrollBox.IsValid())
	{
		return;
	}
	WatchListScrollBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	const auto& WatchedProps = Sub->GetWatchedProperties();
	CachedWatchpointCount = Sub->GetWatchpointRules().Num();

	// Section 1: Pinned Variables
	WatchListScrollBox->AddSlot().Padding(2.f, 2.f, 2.f, 4.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("PINNED WATCHES (%d)"), WatchedProps.Num())))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
		.ColorAndOpacity(QuickWatchTheme::AccentCyan)
	];

	if (WatchedProps.Num() == 0)
	{
		WatchListScrollBox->AddSlot().Padding(4.f, 2.f, 4.f, 8.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No pinned watches yet. Use [+Pin] in the Inspect tab.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
	}
	else
	{
		for (int32 WatchIdx = 0; WatchIdx < WatchedProps.Num(); ++WatchIdx)
		{
			const FWatchedPropertyEntry& Entry = WatchedProps[WatchIdx];
			if (bWatchChangedOnly && Entry.ChangeCount == 0)
			{
				continue;
			}

			TWeakObjectPtr<UObject> TargetWeak = Entry.TargetObject;
			const FName PropName = Entry.PropertyName;
			const FSlateBrush* RowBg = (WatchIdx % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			WatchListScrollBox->AddSlot().Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SVerticalBox)
						.Clipping(EWidgetClipping::ClipToBounds)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Entry.DisplayLabel))
							.ToolTipText(FText::FromString(Entry.DisplayLabel))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity_Lambda([this, WatchIdx]()
							{
								if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
								{
									const auto& List = S->GetWatchedProperties();
									if (List.IsValidIndex(WatchIdx))
									{
										if (FPlatformTime::Seconds() - List[WatchIdx].LastChangedTime < 0.75)
										{
											return FSlateColor(QuickWatchTheme::AccentGreen);
										}
									}
								}
								return FSlateColor(QuickWatchTheme::TextSecondary);
							})
							.Text_Lambda([this, WatchIdx]()
							{
								if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
								{
									const auto& List = S->GetWatchedProperties();
									if (List.IsValidIndex(WatchIdx))
									{
										const FWatchedPropertyEntry& E = List[WatchIdx];
										if (!E.PreviousValue.IsEmpty() && E.PreviousValue != E.LastValue)
										{
											return FText::FromString(FString::Printf(TEXT("%s  ->  %s   (%llu chg)"), *E.PreviousValue, *E.LastValue, static_cast<unsigned long long>(E.ChangeCount)));
										}
										return FText::FromString(FString::Printf(TEXT("%s   (%llu chg)"), *E.LastValue, static_cast<unsigned long long>(E.ChangeCount)));
									}
								}
								return FText::GetEmpty();
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity_Lambda([this, WatchIdx]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetWatchedProperties();
								if (List.IsValidIndex(WatchIdx) && List[WatchIdx].bGraphEnabled && ActiveGraphWatchIndex == WatchIdx)
								{
									return FSlateColor(QuickWatchTheme::BtnActive);
								}
							}
							return FSlateColor(QuickWatchTheme::BtnDefault);
						})
						.OnClicked_Lambda([this, WatchIdx]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								auto& List = S->GetWatchedPropertiesMutable();
								if (List.IsValidIndex(WatchIdx))
								{
									List[WatchIdx].bGraphEnabled = true;
									ActiveGraphWatchIndex = WatchIdx;
									UpdateGraphWidget();
									SetStatusMessage(FString::Printf(TEXT("Graphing %s"), *List[WatchIdx].DisplayLabel));
								}
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("Graph")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Copy"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this, WatchIdx]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& List = S->GetWatchedProperties();
								if (List.IsValidIndex(WatchIdx))
								{
									FPlatformApplicationMisc::ClipboardCopy(*List[WatchIdx].LastValue);
									SetStatusMessage(TEXT("Copied value to clipboard."));
								}
							}
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("x"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this, TargetWeak, PropName]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->RemovePropertyWatchInternal(TargetWeak.Get(), PropName);
								RebuildWatchTab();
							}
							return FReply::Handled();
						}))
					]
				]
			];
		}
	}

	// Section 2: Conditional Watchpoints
	const auto& Rules = Sub->GetWatchpointRules();
	WatchListScrollBox->AddSlot().Padding(2.f, 10.f, 2.f, 4.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("CONDITIONAL WATCHPOINTS (%d)"), Rules.Num())))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
		.ColorAndOpacity(QuickWatchTheme::AccentAmber)
	];

	if (Rules.Num() == 0)
	{
		WatchListScrollBox->AddSlot().Padding(4.f, 2.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No watchpoint rules configured. Add one above (e.g. Health < 25).")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
	}
	else
	{
		for (int32 RuleIdx = 0; RuleIdx < Rules.Num(); ++RuleIdx)
		{
			const FQuickWatchWatchpointRule& Rule = Rules[RuleIdx];
			const uint32 RuleId = Rule.RuleId;
			const FSlateBrush* RowBg = (RuleIdx % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			WatchListScrollBox->AddSlot().Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SVerticalBox)
						.Clipping(EWidgetClipping::ClipToBounds)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Rule.RuleName))
							.ToolTipText(FText::FromString(Rule.RuleName))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity_Lambda([this, RuleId]()
							{
								if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
								{
									for (const FQuickWatchWatchpointRule& R : S->GetWatchpointRules())
									{
										if (R.RuleId == RuleId)
										{
											if (!R.bEnabled) return FSlateColor(QuickWatchTheme::TextMuted);
											return FSlateColor(R.bCurrentlyTriggered ? QuickWatchTheme::DangerRed : QuickWatchTheme::TextPrimary);
										}
									}
								}
								return FSlateColor(QuickWatchTheme::TextPrimary);
							})
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(QuickWatchTheme::TextSecondary)
							.Text_Lambda([this, RuleId]()
							{
								if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
								{
									for (const FQuickWatchWatchpointRule& R : S->GetWatchpointRules())
									{
										if (R.RuleId == RuleId)
										{
											return FText::FromString(FString::Printf(TEXT("Hits: %llu  |  State: %s  |  Last: %s"),
												static_cast<unsigned long long>(R.TriggerCount),
												R.bCurrentlyTriggered ? TEXT("TRIGGERED") : TEXT("Armed"),
												R.LastObservedValue.IsEmpty() ? TEXT("-") : *R.LastObservedValue));
										}
									}
								}
								return FText::GetEmpty();
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity_Lambda([this, RuleId]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								for (const FQuickWatchWatchpointRule& R : S->GetWatchpointRules())
								{
									if (R.RuleId == RuleId)
									{
										return FSlateColor(R.bEnabled ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault);
									}
								}
							}
							return FSlateColor(QuickWatchTheme::BtnDefault);
						})
						.OnClicked_Lambda([this, RuleId]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								for (const FQuickWatchWatchpointRule& R : S->GetWatchpointRules())
								{
									if (R.RuleId == RuleId)
									{
										S->SetWatchpointEnabled(RuleId, !R.bEnabled);
										break;
									}
								}
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this, RuleId]()
							{
								if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
								{
									for (const FQuickWatchWatchpointRule& R : S->GetWatchpointRules())
									{
										if (R.RuleId == RuleId)
										{
											return FText::FromString(R.bEnabled ? TEXT("ON") : TEXT("OFF"));
										}
									}
								}
								return FText::FromString(TEXT("OFF"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("x"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this, RuleId]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->RemoveWatchpointRule(RuleId);
								RebuildWatchTab();
							}
							return FReply::Handled();
						}))
					]
				]
			];
		}
	}
}

void SQuickWatchOverlay::UpdateGraphWidget()
{
	if (!GraphWidget.IsValid())
	{
		return;
	}
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	const auto& List = Sub->GetWatchedProperties();
	if (List.IsValidIndex(ActiveGraphWatchIndex) && List[ActiveGraphWatchIndex].bGraphEnabled)
	{
		GraphWidget->SetSeriesData(List[ActiveGraphWatchIndex].DisplayLabel, List[ActiveGraphWatchIndex].GraphSeries, Sub->GetNumericPrecision());
		return;
	}

	for (int32 Idx = 0; Idx < List.Num(); ++Idx)
	{
		if (List[Idx].bGraphEnabled)
		{
			ActiveGraphWatchIndex = Idx;
			GraphWidget->SetSeriesData(List[Idx].DisplayLabel, List[Idx].GraphSeries, Sub->GetNumericPrecision());
			return;
		}
	}
	GraphWidget->ClearData();
}

// ============================================================================
// 2. FUNCTIONS TAB (v1.0 Quick Actions + Reflected UFunction Browser + Monitor)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildFunctionsTab()
{
	return SNew(SVerticalBox)

		// Beginner-Friendly 1-Line Guide
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				return FText::FromString(bOnlyOutputPinFunctions
					? TEXT("Showing only functions with output pins (values you can debug). Pin zero-input getters live or monitor calls.")
					: TEXT("Showing all reflected functions (including void actions without output pins)."));
			})
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.ColorAndOpacity(QuickWatchTheme::TextSecondary)
			.AutoWrapText(true)
		]

		// Clean Top Toolbar: Search + Outputs-Only Toggle + Engine Toggle + CSV + Clear
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SEditableTextBox)
				.HintText(FText::FromString(TEXT("Search debuggable functions (e.g. GetHealth, IsArmed, Speed)...")))
				.OnTextChanged_Lambda([this](const FText& NewText)
				{
					FunctionSearchFilter = NewText.ToString();
					RebuildFunctionsTab();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("When ON, only shows functions that have output pins / return values for easy debugging")))
				.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bOnlyOutputPinFunctions ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault); })
				.OnClicked_Lambda([this]()
				{
					bOnlyOutputPinFunctions = !bOnlyOutputPinFunctions;
					RebuildFunctionsTab();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return FText::FromString(bOnlyOutputPinFunctions ? TEXT("Outputs Only: ON") : TEXT("All Functions")); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ToolTipText(FText::FromString(TEXT("Include built-in Unreal Engine base class functions")))
				.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bShowEngineFunctions ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault); })
				.OnClicked_Lambda([this]()
				{
					bShowEngineFunctions = !bShowEngineFunctions;
					RebuildFunctionsTab();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return FText::FromString(bShowEngineFunctions ? TEXT("Engine: ON") : TEXT("Engine: OFF")); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				MakeColorButton(TEXT("CSV"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
				{
					if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						const FString Csv = QuickWatchSession::ExportFunctionHistoryToCsv(S->GetFunctionCallHistory());
						FPlatformApplicationMisc::ClipboardCopy(*Csv);
						SetStatusMessage(TEXT("Function call history CSV copied."));
					}
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				MakeColorButton(TEXT("Clear"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						S->ClearFunctionHistory();
						RebuildFunctionsTab();
						SetStatusMessage(TEXT("Function call history cleared."));
					}
					return FReply::Handled();
				}))
			]
		]

		// Unified Scroll Box: Auto-Collapsed Quick Actions + Clean Debuggable Function Cards
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.MaxDesiredHeight(150.f)
				.Visibility_Lambda([this]()
				{
					const UQuickWatchSubsystem* S = WeakSubsystem.Get();
					return (S && S->GetRegisteredActions().Num() > 0) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					BuildActionsTab()
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 4.f, 0.f, 0.f)
			[
				SAssignNew(FunctionsBrowserScrollBox, SScrollBox)
			]
		];
}

void SQuickWatchOverlay::RebuildFunctionsTab()
{
	if (!FunctionsBrowserScrollBox.IsValid())
	{
		return;
	}
	FunctionsBrowserScrollBox->ClearChildren();

	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	CachedFunctionHistoryCount = Sub->GetFunctionCallHistory().Num();

	// Section 1: Active Function Monitors (only shown when you have active monitors — zero clutter when empty!)
	const auto& Monitors = Sub->GetFunctionMonitors();
	if (Monitors.Num() > 0)
	{
		FunctionsBrowserScrollBox->AddSlot().Padding(2.f, 2.f, 2.f, 4.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("ACTIVE FUNCTION MONITORS (%d)"), Monitors.Num())))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.ColorAndOpacity(QuickWatchTheme::AccentAmber)
		];

		int32 MonIdx = 0;
		for (const auto& Pair : Monitors)
		{
			const FQuickWatchFunctionMonitorEntry& M = Pair.Value;
			const FString ClsName = M.OwningClassName;
			const FString FnName = M.FunctionName;
			const FSlateBrush* RowBg = (MonIdx++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			FunctionsBrowserScrollBox->AddSlot().Padding(0.f, 2.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(10.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SVerticalBox)
						.Clipping(EWidgetClipping::ClipToBounds)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("%s  (%s)"), *FnName, *ClsName)))
							.ToolTipText(FText::FromString(FString::Printf(TEXT("%s (%s)"), *FnName, *ClsName)))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::AccentGreen)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("Calls: %llu   •   Avg: %.3f ms   •   Max: %.3f ms"),
								static_cast<unsigned long long>(M.InvocationCount), M.GetAverageDurationMs(), M.MaxDurationMs)))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(QuickWatchTheme::TextSecondary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeColorButton(TEXT("Stop"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this, ClsName, FnName]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								S->DisableFunctionMonitor(ClsName, FnName);
								RebuildFunctionsTab();
							}
							return FReply::Handled();
						}))
					]
				]
			];
		}
	}

	// Section 2: Recent Monitored Call History (latest 10, only shown when calls exist)
	const auto& History = Sub->GetFunctionCallHistory();
	if (History.Num() > 0)
	{
		FunctionsBrowserScrollBox->AddSlot().Padding(2.f, 8.f, 2.f, 3.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("RECENT CALLS (%d)"), History.Num())))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(QuickWatchTheme::AccentCyan)
		];

		const int32 StartIdx = FMath::Max(0, History.Num() - 10);
		for (int32 HistIdx = History.Num() - 1; HistIdx >= StartIdx; --HistIdx)
		{
			const FQuickWatchFunctionCallRecord& Rec = History[HistIdx];
			const FString CallLine = FString::Printf(TEXT("[%.2fs] %s -> %s (%.3f ms)%s"),
				Rec.TimestampSeconds, *Rec.TargetObjectName, *Rec.FunctionName, Rec.DurationMs,
				Rec.bIsSlow ? TEXT("  [SLOW]") : TEXT(""));
			FunctionsBrowserScrollBox->AddSlot().Padding(4.f, 1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(CallLine))
				.ToolTipText(FText::FromString(CallLine))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Clipping(EWidgetClipping::ClipToBounds)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(Rec.bIsSlow ? QuickWatchTheme::DangerRed : QuickWatchTheme::TextSecondary)
			];
		}
	}

	// Section 3: Debuggable Functions Browser (Output Pins Only by default!)
	AActor* Target = SelectedActor.Get();
	if (!Target)
	{
		FunctionsBrowserScrollBox->AddSlot().Padding(6.f, 12.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Select an actor in the Inspect tab first to browse its debuggable functions.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
		return;
	}

	TArray<FQuickWatchFunctionInfo> AllFuncs;
	QuickWatchReflection::EnumerateClassFunctions(Target->GetClass(), AllFuncs, bShowEngineFunctions);

	TArray<FQuickWatchFunctionInfo> FilteredFuncs;
	for (const FQuickWatchFunctionInfo& Info : AllFuncs)
	{
		const bool bHasOutputPin = !Info.ReturnTypeName.IsEmpty() || Info.Outputs.Num() > 0;
		if (bOnlyOutputPinFunctions && !bHasOutputPin)
		{
			continue;
		}

		const FString FnName = Info.FunctionName.ToString();
		if (!FunctionSearchFilter.IsEmpty() && !FnName.Contains(FunctionSearchFilter) && !Info.OwningClassName.Contains(FunctionSearchFilter))
		{
			continue;
		}

		FilteredFuncs.Add(Info);
	}

	FunctionsBrowserScrollBox->AddSlot().Padding(2.f, 8.f, 2.f, 6.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(
			TEXT("%s ON %s (%d)"),
			bOnlyOutputPinFunctions ? TEXT("OUTPUT FUNCTIONS") : TEXT("ALL FUNCTIONS"),
			*Target->GetActorNameOrLabel(),
			FilteredFuncs.Num())))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
		.ColorAndOpacity(QuickWatchTheme::AccentCyan)
	];

	if (FilteredFuncs.Num() == 0)
	{
		FunctionsBrowserScrollBox->AddSlot().Padding(6.f, 6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(bOnlyOutputPinFunctions
				? TEXT("No functions with output pins found on this actor. Try turning 'Engine: ON' or switching to 'All Functions'.")
				: TEXT("No matching functions found.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
			.AutoWrapText(true)
		];
		return;
	}

	TWeakObjectPtr<AActor> WeakTarget = Target;
	int32 ShownCount = 0;
	for (const FQuickWatchFunctionInfo& Info : FilteredFuncs)
	{
		if (ShownCount >= 120)
		{
			break;
		}

		const FString FnName = Info.FunctionName.ToString();
		const FString ClsName = Info.OwningClassName;
		const bool bMonitored = Sub->IsFunctionMonitored(ClsName, FnName);
		const FSlateBrush* RowBg = (ShownCount++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

		// Build human-readable Output Pin badge text
		TArray<FString> OutputParts;
		if (!Info.ReturnTypeName.IsEmpty())
		{
			OutputParts.Add(Info.ReturnTypeName);
		}
		for (const FQuickWatchFunctionParamInfo& OutP : Info.Outputs)
		{
			OutputParts.Add(FString::Printf(TEXT("%s (%s)"), *OutP.Name, *OutP.TypeName));
		}
		const FString OutputBadge = OutputParts.Num() > 0
			? FString::Printf(TEXT("OUT -> %s"), *FString::Join(OutputParts, TEXT(", ")))
			: TEXT("No output (void)");

		// Build beginner-friendly Input summary
		FString InputSummary;
		if (Info.Inputs.Num() == 0)
		{
			InputSummary = TEXT("No inputs needed  •  Ready to debug");
		}
		else
		{
			TArray<FString> InParts;
			for (const FQuickWatchFunctionParamInfo& InP : Info.Inputs)
			{
				InParts.Add(FString::Printf(TEXT("%s (%s)"), *InP.Name, *InP.TypeName));
			}
			InputSummary = FString::Printf(TEXT("Inputs: %s"), *FString::Join(InParts, TEXT(", ")));
		}

		UFunction* FoundFn = Target->FindFunction(Info.FunctionName);
		const bool bCanPinGetter = FoundFn && QuickWatchReflection::IsSafeZeroParamGetter(FoundFn);
		const FName FnPathName(*FnName);

		FunctionsBrowserScrollBox->AddSlot().Padding(0.f, 3.f)
		[
			SNew(SBorder)
			.BorderImage(RowBg)
			.Padding(FMargin(10.f, 7.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SVerticalBox)
					.Clipping(EWidgetClipping::ClipToBounds)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FnName))
							.ToolTipText(FText::FromString(FString::Printf(TEXT("%s  (%s)"), *FnName, *ClsName)))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Clipping(EWidgetClipping::ClipToBounds)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
						[
							SNew(SBox)
							.MaxDesiredWidth(200.f)
							.Clipping(EWidgetClipping::ClipToBounds)
							[
								SNew(SBorder)
								.BorderImage(CardBgBrush.Get())
								.Padding(FMargin(6.f, 1.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(OutputBadge))
									.ToolTipText(FText::FromString(OutputBadge))
									.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
									.ColorAndOpacity(OutputParts.Num() > 0 ? QuickWatchTheme::AccentCyan : QuickWatchTheme::TextMuted)
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(InputSummary))
						.ToolTipText(FText::FromString(InputSummary))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Clipping(EWidgetClipping::ClipToBounds)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextSecondary)
					]
				]

				// Live + Pin button for zero-input output getters!
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f)
				[
					SNew(SBox)
					.Visibility(bCanPinGetter ? EVisibility::Visible : EVisibility::Collapsed)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ToolTipText(FText::FromString(TEXT("Pin this function's live return value to the HUD")))
						.ButtonColorAndOpacity_Lambda([this, WeakTarget, FnPathName]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FSlateColor((S && S->IsPropertyWatched(WeakTarget.Get(), FnPathName)) ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnActive);
						})
						.OnClicked_Lambda([this, WeakTarget, FnPathName, FnName]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (AActor* Act = WeakTarget.Get())
								{
									if (S->IsPropertyWatched(Act, FnPathName))
									{
										S->RemovePropertyWatchInternal(Act, FnPathName);
										SetStatusMessage(FString::Printf(TEXT("Unpinned %s"), *FnName));
									}
									else
									{
										S->AddPropertyWatchInternal(Act, FnPathName, FnName, TEXT("OutputFn"));
										SetStatusMessage(FString::Printf(TEXT("Pinned live output of %s to HUD"), *FnName));
									}
								}
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this, WeakTarget, FnPathName]()
							{
								const UQuickWatchSubsystem* S = WeakSubsystem.Get();
								return FText::FromString((S && S->IsPropertyWatched(WeakTarget.Get(), FnPathName)) ? TEXT("Pinned") : TEXT("+ Pin"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
				]

				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f)
				[
					MakeColorButton(bMonitored ? TEXT("Monitored") : TEXT("Monitor"),
						bMonitored ? QuickWatchTheme::BtnPinned : QuickWatchTheme::BtnDefault,
						FOnClicked::CreateLambda([this, ClsName, FnName, bMonitored]()
						{
							if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								if (bMonitored) S->DisableFunctionMonitor(ClsName, FnName);
								else S->EnableFunctionMonitor(ClsName, FnName, SelectedActor.Get());
								RebuildFunctionsTab();
							}
							return FReply::Handled();
						}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f)
				[
					SNew(SBox)
					.Visibility(Info.bIsZeroParamCallable ? EVisibility::Visible : EVisibility::Collapsed)
					[
						MakeColorButton(TEXT("Test"), QuickWatchTheme::BtnAmber, FOnClicked::CreateLambda([this, FnName]()
						{
							if (AActor* Act = SelectedActor.Get())
							{
								if (UFunction* Fn = Act->FindFunction(FName(*FnName)))
								{
									const double T0 = FPlatformTime::Seconds();
									const bool bOk = QuickWatchReflection::ExecuteZeroParamFunction(Act, Fn);
									const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
									if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
									{
										S->RecordFunctionCallInternal(Act, Act->GetClass()->GetName(), FnName, Ms, TEXT(""), TEXT(""), bOk ? TEXT("OK") : TEXT("FAIL"));
									}
									SetStatusMessage(FString::Printf(TEXT("Tested %s (%.3f ms)"), *FnName, Ms));
									RebuildFunctionsTab();
								}
							}
							return FReply::Handled();
						}))
					]
				]
			]
		];
	}
}

// ============================================================================
// 3. TIMELINE TAB (Sampled vs Instrumented Unified Event Stream + Bookmarks)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildTimelineTab()
{
	return SNew(SVerticalBox)

		// Search & Controls
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 5.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SEditableTextBox)
				.HintText(FText::FromString(TEXT("Search timeline events (property, object, alert)...")))
				.OnTextChanged_Lambda([this](const FText& NewText)
				{
					TimelineSearchFilter = NewText.ToString();
					RebuildTimelineTab();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&NeutralBtnStyle)
				.ButtonColorAndOpacity_Lambda([this]()
				{
					const UQuickWatchSubsystem* S = WeakSubsystem.Get();
					return FSlateColor((S && S->IsTimelinePaused()) ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault);
				})
				.OnClicked_Lambda([this]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						S->SetTimelinePaused(!S->IsTimelinePaused());
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text_Lambda([this]()
					{
						const UQuickWatchSubsystem* S = WeakSubsystem.Get();
						return FText::FromString((S && S->IsTimelinePaused()) ? TEXT("Resume") : TEXT("Pause"));
					})
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				MakeColorButton(TEXT("Clear"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						S->ClearTimeline();
						RebuildTimelineTab();
						SetStatusMessage(TEXT("Timeline cleared."));
					}
					return FReply::Handled();
				}))
			]
		]

		// Bookmark Input Bar
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SAssignNew(BookmarkTextBox, SEditableTextBox)
				.HintText(FText::FromString(TEXT("Bookmark label (e.g. 'Bug repro starts here')...")))
				.OnTextChanged_Lambda([this](const FText& NewText) { BookmarkInput = NewText.ToString(); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeColorButton(TEXT("+ Bookmark"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this]()
				{
					if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						const FString Label = BookmarkInput.TrimStartAndEnd().IsEmpty() ? TEXT("Bookmark") : BookmarkInput.TrimStartAndEnd();
						S->AddBookmarkInternal(Label);
						if (BookmarkTextBox.IsValid()) BookmarkTextBox->SetText(FText::GetEmpty());
						BookmarkInput.Empty();
						RebuildTimelineTab();
						SetStatusMessage(FString::Printf(TEXT("Added bookmark: %s"), *Label));
					}
					return FReply::Handled();
				}))
			]
		]

		// Event List
		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(TimelineScrollBox, SScrollBox)
		];
}

void SQuickWatchOverlay::RebuildTimelineTab()
{
	if (!TimelineScrollBox.IsValid())
	{
		return;
	}
	TimelineScrollBox->ClearChildren();

	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}

	const auto& Events = Sub->GetTimelineEvents();
	CachedTimelineCount = Events.Num();

	if (Events.Num() == 0)
	{
		TimelineScrollBox->AddSlot().Padding(6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No timeline events yet. Pin variables, add watchpoints, or click [+ Bookmark].\nSampled changes are tagged [SAMPLED]; explicit hooks/bookmarks are tagged [INSTRUMENTED].")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
			.AutoWrapText(true)
		];
		return;
	}

	int32 ShownCount = 0;
	for (int32 EvtIdx = Events.Num() - 1; EvtIdx >= 0 && ShownCount < 150; --EvtIdx)
	{
		const FQuickWatchTimelineEvent& E = Events[EvtIdx];
		if (!TimelineSearchFilter.IsEmpty())
		{
			const bool bMatch = E.Message.Contains(TimelineSearchFilter)
				|| E.ObjectName.Contains(TimelineSearchFilter)
				|| E.PropertyOrFunction.Contains(TimelineSearchFilter)
				|| E.CurrentValue.Contains(TimelineSearchFilter);
			if (!bMatch)
			{
				continue;
			}
		}

		const bool bSampled = (E.SourceKind == EQuickWatchEventSource::Sampled);
		const FString OriginTag = bSampled ? TEXT("[SAMPLED]") : TEXT("[INSTRUMENTED]");
		const FString KindTag = QuickWatchOverlayTabsHelper::EventTypeTag(E.EventType);
		const FLinearColor AccentColor = (E.EventType == EQuickWatchTimelineEventType::WatchpointTriggered)
			? QuickWatchTheme::DangerRed
			: (E.EventType == EQuickWatchTimelineEventType::Bookmark
				? QuickWatchTheme::AccentAmber
				: (bSampled ? QuickWatchTheme::AccentCyan : QuickWatchTheme::AccentGreen));
		const FSlateBrush* RowBg = (ShownCount++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

		FString DetailLine = E.Message;
		if (!E.PreviousValue.IsEmpty() || !E.CurrentValue.IsEmpty())
		{
			DetailLine = FString::Printf(TEXT("%s.%s :  %s  ->  %s"), *E.ObjectName, *E.PropertyOrFunction, *E.PreviousValue, *E.CurrentValue);
		}

		TimelineScrollBox->AddSlot().Padding(0.f, 1.f)
		[
			SNew(SBorder)
			.BorderImage(RowBg)
			.Padding(FMargin(8.f, 4.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("#%llu  [%.2fs]  %s  [%s]"), static_cast<unsigned long long>(E.EventId), E.TimestampSeconds, *OriginTag, *KindTag)))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
					.ColorAndOpacity(AccentColor)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(DetailLine))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					.AutoWrapText(true)
				]
			]
		];
	}
}

// ============================================================================
// 4. COMPARE TAB (Object A vs B & Snapshot A vs B State Diff)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildCompareTab()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(8.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextSecondary)
					.Text_Lambda([this]()
					{
						const FString AName = CompareObjectA.IsValid() ? CompareObjectA->GetName() : TEXT("<Not Set>");
						const FString BName = CompareObjectB.IsValid() ? CompareObjectB->GetName() : TEXT("<Not Set>");
						const int32 SnapCount = WeakSubsystem.IsValid() ? WeakSubsystem->GetStoredSnapshots().Num() : 0;
						return FText::FromString(FString::Printf(TEXT("Object A: %s   |   Object B: %s   |   Snapshots: %d"), *AName, *BName, SnapCount));
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						MakeColorButton(TEXT("Compare A vs B"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this]()
						{
							if (!CompareObjectA.IsValid() || !CompareObjectB.IsValid())
							{
								SetStatusMessage(TEXT("Use [Set Cmp A] and [Set Cmp B] in the Inspect tab first."));
								return FReply::Handled();
							}
							const int32 Prec = WeakSubsystem.IsValid() ? WeakSubsystem->GetNumericPrecision() : 2;
							LastDiffResult = QuickWatchReflection::CompareObjects(CompareObjectA.Get(), CompareObjectB.Get(), bShowEngineProps, Prec);
							RebuildCompareTab();
							SetStatusMessage(FString::Printf(TEXT("Compared objects: %d diff, %d match, %d missing."),
								LastDiffResult.DifferentCount, LastDiffResult.MatchingCount, LastDiffResult.MissingCount));
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						MakeColorButton(TEXT("Compare Last 2 Snaps"), QuickWatchTheme::BtnAmber, FOnClicked::CreateLambda([this]()
						{
							if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
							{
								const auto& Snaps = S->GetStoredSnapshots();
								if (Snaps.Num() < 2)
								{
									SetStatusMessage(TEXT("Capture at least 2 snapshots using [Snapshot] in Inspect."));
									return FReply::Handled();
								}
								LastDiffResult = QuickWatchReflection::CompareSnapshots(Snaps[Snaps.Num() - 2], Snaps[Snaps.Num() - 1]);
								RebuildCompareTab();
								SetStatusMessage(FString::Printf(TEXT("Compared last 2 snapshots: %d diff."), LastDiffResult.DifferentCount));
							}
							return FReply::Handled();
						}))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						MakeColorButton(TEXT("All"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]() { ActiveDiffFilter = EDiffFilter::All; RebuildCompareTab(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						MakeColorButton(TEXT("Different"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this]() { ActiveDiffFilter = EDiffFilter::Different; RebuildCompareTab(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 3.f, 0.f)
					[
						MakeColorButton(TEXT("Matching"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this]() { ActiveDiffFilter = EDiffFilter::Identical; RebuildCompareTab(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeColorButton(TEXT("Missing"), QuickWatchTheme::BtnAmber, FOnClicked::CreateLambda([this]() { ActiveDiffFilter = EDiffFilter::Missing; RebuildCompareTab(); return FReply::Handled(); }))
					]
				]
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(CompareScrollBox, SScrollBox)
		];
}

void SQuickWatchOverlay::RebuildCompareTab()
{
	if (!CompareScrollBox.IsValid())
	{
		return;
	}
	CompareScrollBox->ClearChildren();

	if (LastDiffResult.Entries.Num() == 0)
	{
		CompareScrollBox->AddSlot().Padding(6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No comparison run yet.\nIn Inspect, click [Set Cmp A] & [Set Cmp B] on two actors, or click [Snapshot] twice over time, then compare here.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
			.AutoWrapText(true)
		];
		return;
	}

	CompareScrollBox->AddSlot().Padding(2.f, 2.f, 2.f, 6.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("%s  vs  %s   (Diff: %d | Match: %d | Missing: %d)"),
			*LastDiffResult.LeftLabel, *LastDiffResult.RightLabel,
			LastDiffResult.DifferentCount, LastDiffResult.MatchingCount, LastDiffResult.MissingCount)))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
		.ColorAndOpacity(QuickWatchTheme::AccentCyan)
	];

	int32 RowIdx = 0;
	for (const FQuickWatchDiffEntry& Entry : LastDiffResult.Entries)
	{
		if (ActiveDiffFilter == EDiffFilter::Different && Entry.Status != EQuickWatchDiffStatus::Different) continue;
		if (ActiveDiffFilter == EDiffFilter::Identical && Entry.Status != EQuickWatchDiffStatus::Matching) continue;
		if (ActiveDiffFilter == EDiffFilter::Missing && Entry.Status != EQuickWatchDiffStatus::OnlyInLeft && Entry.Status != EQuickWatchDiffStatus::OnlyInRight) continue;
		if (RowIdx >= 200) break;

		const FLinearColor StatusColor = (Entry.Status == EQuickWatchDiffStatus::Different)
			? QuickWatchTheme::DangerRed
			: (Entry.Status == EQuickWatchDiffStatus::Matching ? QuickWatchTheme::AccentGreen : QuickWatchTheme::AccentAmber);
		const FSlateBrush* RowBg = (RowIdx++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

		CompareScrollBox->AddSlot().Padding(0.f, 1.f)
		[
			SNew(SBorder)
			.BorderImage(RowBg)
			.Padding(FMargin(8.f, 3.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Entry.PropertyPath))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(StatusColor)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("A: %s   |   B: %s"), *Entry.LeftValue, *Entry.RightValue)))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					.AutoWrapText(true)
				]
			]
		];
	}
}

// ============================================================================
// 5. NETWORK TAB (Multi-PIE Server vs Client Sync + Instrumented RPC Log)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildNetworkTab()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SEditableTextBox)
				.HintText(FText::FromString(TEXT("Filter replicated actors by name or class...")))
				.OnTextChanged_Lambda([this](const FText& NewText)
				{
					NetworkSearchFilter = NewText.ToString();
					RebuildNetworkTab();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				MakeColorButton(TEXT("Refresh Net"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this]()
				{
					RebuildNetworkTab();
					SetStatusMessage(TEXT("Multiplayer sync state refreshed."));
					return FReply::Handled();
				}))
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(NetworkScrollBox, SScrollBox)
		];
}

void SQuickWatchOverlay::RebuildNetworkTab()
{
	if (!NetworkScrollBox.IsValid())
	{
		return;
	}
	NetworkScrollBox->ClearChildren();

	TArray<FQuickWatchWorldInfo> Worlds;
	QuickWatchNetwork::EnumerateGameWorlds(Worlds);

	FString WorldsLine = TEXT("Active Worlds: ");
	for (int32 WIdx = 0; WIdx < Worlds.Num(); ++WIdx)
	{
		if (WIdx > 0) WorldsLine += TEXT("  |  ");
		WorldsLine += FString::Printf(TEXT("[%s] %d actors"), *Worlds[WIdx].WorldLabel, Worlds[WIdx].ActorCount);
	}

	NetworkScrollBox->AddSlot().Padding(2.f, 2.f, 2.f, 6.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(WorldsLine))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
		.ColorAndOpacity(QuickWatchTheme::AccentCyan)
		.AutoWrapText(true)
	];

	const int32 Prec = WeakSubsystem.IsValid() ? WeakSubsystem->GetNumericPrecision() : 2;
	TArray<FQuickWatchNetActorSummary> Summaries;
	QuickWatchNetwork::BuildMultiplayerComparison(Summaries, NetworkSearchFilter, Prec);

	if (Summaries.Num() == 0)
	{
		NetworkScrollBox->AddSlot().Padding(4.f, 2.f, 4.f, 8.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No replicated actors matched. Run PIE with Listen/Dedicated Server + Clients to inspect cross-world replication sync.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
			.AutoWrapText(true)
		];
	}
	else
	{
		int32 RowIdx = 0;
		for (const FQuickWatchNetActorSummary& Summary : Summaries)
		{
			if (RowIdx >= 60) break;
			const FSlateBrush* RowBg = (RowIdx++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			FString InstancesSummary;
			for (int32 IIdx = 0; IIdx < Summary.Instances.Num(); ++IIdx)
			{
				const FQuickWatchNetInstanceValue& Inst = Summary.Instances[IIdx];
				if (IIdx > 0) InstancesSummary += TEXT("  |  ");
				InstancesSummary += FString::Printf(TEXT("%s: %s%s"),
					*Inst.WorldLabel,
					*Inst.NetRole,
					Inst.bHasAuthority ? TEXT(" [AUTH]") : TEXT(""));
			}

			FString PropSummary;
			for (const FQuickWatchNetPropertyComparison& P : Summary.ReplicatedProperties)
			{
				if (P.bHasMismatch)
				{
					if (!PropSummary.IsEmpty()) PropSummary += TEXT("\n");
					FString PerWorld;
					for (const FQuickWatchNetInstanceValue& IV : P.InstanceValues)
					{
						if (!PerWorld.IsEmpty()) PerWorld += TEXT(" | ");
						PerWorld += FString::Printf(TEXT("%s=%s"), *IV.WorldLabel, *IV.Value);
					}
					PropSummary += FString::Printf(TEXT("MISMATCH %s: %s"), *P.PropertyName, *PerWorld);
				}
			}

			NetworkScrollBox->AddSlot().Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s (%s)  |  %s"),
							*Summary.ActorMatchKey, *Summary.ActorClassName,
							Summary.MismatchCount > 0 ? *FString::Printf(TEXT("%d MISMATCH"), Summary.MismatchCount) : TEXT("SYNCED"))))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity(Summary.MismatchCount > 0 ? QuickWatchTheme::DangerRed : QuickWatchTheme::AccentGreen)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s  |  RepProps: %d"),
							*InstancesSummary, Summary.ReplicatedProperties.Num())))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::TextSecondary)
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Visibility(PropSummary.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
						.Text(FText::FromString(PropSummary))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(QuickWatchTheme::AccentAmber)
						.AutoWrapText(true)
					]
				]
			];
		}
	}

	// Instrumented RPC Log
	if (const UQuickWatchSubsystem* Sub = WeakSubsystem.Get())
	{
		const auto& Rpcs = Sub->GetRpcHistory();
		NetworkScrollBox->AddSlot().Padding(2.f, 10.f, 2.f, 4.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("INSTRUMENTED RPC LOG (%d)"), Rpcs.Num())))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.ColorAndOpacity(QuickWatchTheme::AccentAmber)
		];

		if (Rpcs.Num() == 0)
		{
			NetworkScrollBox->AddSlot().Padding(4.f, 2.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("Use QUICK_WATCH_RPC(Actor, \"Server_Fire\", \"Server\", Params) in C++ to log RPCs here.")))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(QuickWatchTheme::TextMuted)
			];
		}
		else
		{
			const int32 StartIdx = FMath::Max(0, Rpcs.Num() - 25);
			for (int32 RpcIdx = Rpcs.Num() - 1; RpcIdx >= StartIdx; --RpcIdx)
			{
				const FQuickWatchRpcRecord& R = Rpcs[RpcIdx];
				NetworkScrollBox->AddSlot().Padding(4.f, 1.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("[%.2fs] [%s] %s::%s (%s) %s"),
						R.TimestampSeconds, *R.WorldLabel, *R.ActorName, *R.RpcName, *R.Direction, *R.ParamsSummary)))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				];
			}
		}
	}
}

// ============================================================================
// 6. SESSIONS TAB (Record, Export JSON v2.0 & Markdown Report, Compare Sessions)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildSessionsTab()
{
	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					MakeColorButton(TEXT("Export JSON"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this]()
					{
						if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
							const FString FilePath = QuickWatchSession::GetSessionsDirectory() / FString::Printf(TEXT("Session_%s.json"), *Stamp);
							if (S->ExportCurrentSessionToFile(FilePath))
							{
								SetStatusMessage(FString::Printf(TEXT("Saved JSON: %s"), *FPaths::GetCleanFilename(FilePath)));
								RebuildSessionsTab();
							}
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					MakeColorButton(TEXT("Export Report (.md)"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this]()
					{
						if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
							const FString FilePath = QuickWatchSession::GetSessionsDirectory() / FString::Printf(TEXT("Report_%s.md"), *Stamp);
							if (S->ExportCurrentReportToFile(FilePath))
							{
								SetStatusMessage(FString::Printf(TEXT("Saved Report: %s"), *FPaths::GetCleanFilename(FilePath)));
								RebuildSessionsTab();
							}
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					MakeColorButton(TEXT("Replay Live"), QuickWatchTheme::BtnActive, FOnClicked::CreateLambda([this]()
					{
						if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							ReplaySession = S->BuildCurrentSessionData();
							ReplaySessionLabel = TEXT("Live Session");
							ReplayDurationSeconds = ReplaySession.Metadata.DurationSeconds;
							for (const FQuickWatchTimelineEvent& Ev : ReplaySession.TimelineEvents)
							{
								ReplayDurationSeconds = FMath::Max(ReplayDurationSeconds, Ev.SessionRelativeSeconds);
							}
							ReplayDurationSeconds = FMath::Max(ReplayDurationSeconds, 0.1);
							ReplayCursorSeconds = ReplayDurationSeconds;
							bReplayPlaying = false;
							bHasReplaySession = true;
							RebuildSessionReplayView();
							SetStatusMessage(FString::Printf(TEXT("Loaded live session for replay (%d events)"), ReplaySession.TimelineEvents.Num()));
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					MakeColorButton(TEXT("Compare A vs B"), QuickWatchTheme::BtnAmber, FOnClicked::CreateLambda([this]()
					{
						if (LoadedSessionPathA.IsEmpty() || LoadedSessionPathB.IsEmpty())
						{
							SetStatusMessage(TEXT("Pick [A] and [B] from the saved sessions list below."));
							return FReply::Handled();
						}
						FQuickWatchSessionData SessA, SessB;
						FString ErrA, ErrB;
						if (QuickWatchSession::LoadSessionFromFile(LoadedSessionPathA, SessA, ErrA)
							&& QuickWatchSession::LoadSessionFromFile(LoadedSessionPathB, SessB, ErrB))
						{
							SessionCompareOutput = QuickWatchSession::CompareSessionsReport(SessA, SessB);
							RebuildSessionsTab();
							SetStatusMessage(TEXT("Session comparison ready."));
						}
						else
						{
							SetStatusMessage(TEXT("Failed to load one of the selected sessions."));
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeColorButton(TEXT("Refresh"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
					{
						RebuildSessionsTab();
						return FReply::Handled();
					}))
				]
			]
		]

		// Interactive Session Replay Scrubber Card (shown when a session is loaded for replay)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.f, 0.f, 14.f, 8.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(10.f)
			.Visibility_Lambda([this]() { return bHasReplaySession ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this]()
						{
							return FText::FromString(FString::Printf(TEXT("REPLAY: %s   |   %.2fs / %.2fs   (%d events)"),
								*ReplaySessionLabel,
								ReplayCursorSeconds,
								ReplayDurationSeconds,
								ReplaySession.TimelineEvents.Num()));
						})
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity(QuickWatchTheme::AccentCyan)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&NeutralBtnStyle)
						.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bReplayPlaying ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnPinned); })
						.OnClicked_Lambda([this]()
						{
							if (!bReplayPlaying && ReplayCursorSeconds >= ReplayDurationSeconds - 0.01)
							{
								ReplayCursorSeconds = 0.0;
							}
							bReplayPlaying = !bReplayPlaying;
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(bReplayPlaying ? TEXT("Pause") : TEXT("Play")); })
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(QuickWatchTheme::TextPrimary)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("< Prev"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							bReplayPlaying = false;
							double PrevTime = 0.0;
							for (const FQuickWatchTimelineEvent& Ev : ReplaySession.TimelineEvents)
							{
								if (Ev.SessionRelativeSeconds < ReplayCursorSeconds - 0.001)
								{
									PrevTime = FMath::Max(PrevTime, Ev.SessionRelativeSeconds);
								}
							}
							ReplayCursorSeconds = PrevTime;
							RebuildSessionReplayView();
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Next >"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
						{
							bReplayPlaying = false;
							double NextTime = ReplayDurationSeconds;
							for (const FQuickWatchTimelineEvent& Ev : ReplaySession.TimelineEvents)
							{
								if (Ev.SessionRelativeSeconds > ReplayCursorSeconds + 0.001)
								{
									NextTime = FMath::Min(NextTime, Ev.SessionRelativeSeconds);
								}
							}
							ReplayCursorSeconds = NextTime;
							RebuildSessionReplayView();
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Close"), QuickWatchTheme::BtnDanger, FOnClicked::CreateLambda([this]()
						{
							bReplayPlaying = false;
							bHasReplaySession = false;
							return FReply::Handled();
						}))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
				[
					SNew(SSlider)
					.Value_Lambda([this]()
					{
						return ReplayDurationSeconds > 0.0
							? static_cast<float>(FMath::Clamp(ReplayCursorSeconds / ReplayDurationSeconds, 0.0, 1.0))
							: 0.0f;
					})
					.OnValueChanged_Lambda([this](float NewVal)
					{
						bReplayPlaying = false;
						ReplayCursorSeconds = static_cast<double>(NewVal) * ReplayDurationSeconds;
						RebuildSessionReplayView();
					})
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.MaxDesiredHeight(220.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(SessionReplayContentBox, SVerticalBox)
						]
					]
				]
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		.Padding(14.f, 0.f, 14.f, 4.f)
		[
			SAssignNew(SessionsScrollBox, SScrollBox)
		];
}

void SQuickWatchOverlay::RebuildSessionsTab()
{
	if (!SessionsScrollBox.IsValid())
	{
		return;
	}
	SessionsScrollBox->ClearChildren();

	SessionsScrollBox->AddSlot().Padding(2.f, 2.f, 2.f, 4.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("Sessions Dir: %s"), *QuickWatchSession::GetSessionsDirectory())))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
		.ColorAndOpacity(QuickWatchTheme::TextMuted)
		.AutoWrapText(true)
	];

	TArray<FString> Files;
	QuickWatchSession::ListSavedSessionFiles(Files);

	if (Files.Num() == 0)
	{
		SessionsScrollBox->AddSlot().Padding(6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No saved sessions yet. Click [Rec] in the top bar or [Export JSON] / [Export Report (.md)] above.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
			.AutoWrapText(true)
		];
	}
	else
	{
		for (int32 FileIdx = 0; FileIdx < Files.Num(); ++FileIdx)
		{
			const FString FullPath = Files[FileIdx];
			const FString FileName = FPaths::GetCleanFilename(FullPath);
			const FSlateBrush* RowBg = (FileIdx % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();

			SessionsScrollBox->AddSlot().Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FileName))
						.ToolTipText(FText::FromString(FileName))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Clipping(EWidgetClipping::ClipToBounds)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(TEXT("Replay"), QuickWatchTheme::BtnPinned,
							FOnClicked::CreateLambda([this, FullPath, FileName]()
							{
								FQuickWatchSessionData Loaded;
								FString Err;
								if (QuickWatchSession::LoadSessionFromFile(FullPath, Loaded, Err))
								{
									ReplaySession = MoveTemp(Loaded);
									ReplaySessionLabel = FileName;
									ReplayDurationSeconds = ReplaySession.Metadata.DurationSeconds;
									for (const FQuickWatchTimelineEvent& Ev : ReplaySession.TimelineEvents)
									{
										ReplayDurationSeconds = FMath::Max(ReplayDurationSeconds, Ev.SessionRelativeSeconds);
									}
									ReplayDurationSeconds = FMath::Max(ReplayDurationSeconds, 0.1);
									ReplayCursorSeconds = 0.0;
									bReplayPlaying = false;
									bHasReplaySession = true;
									RebuildSessionReplayView();
									SetStatusMessage(FString::Printf(TEXT("Loaded replay: %s (%d events)"), *FileName, ReplaySession.TimelineEvents.Num()));
								}
								else
								{
									SetStatusMessage(FString::Printf(TEXT("Failed to load replay: %s"), *Err));
								}
								return FReply::Handled();
							}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(LoadedSessionPathA == FullPath ? TEXT("[A]") : TEXT("A"),
							LoadedSessionPathA == FullPath ? QuickWatchTheme::BtnActive : QuickWatchTheme::BtnDefault,
							FOnClicked::CreateLambda([this, FullPath, FileName]()
							{
								LoadedSessionPathA = FullPath;
								RebuildSessionsTab();
								SetStatusMessage(FString::Printf(TEXT("Session A = %s"), *FileName));
								return FReply::Handled();
							}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						MakeColorButton(LoadedSessionPathB == FullPath ? TEXT("[B]") : TEXT("B"),
							LoadedSessionPathB == FullPath ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnDefault,
							FOnClicked::CreateLambda([this, FullPath, FileName]()
							{
								LoadedSessionPathB = FullPath;
								RebuildSessionsTab();
								SetStatusMessage(FString::Printf(TEXT("Session B = %s"), *FileName));
								return FReply::Handled();
							}))
					]
				]
			];
		}
	}

	if (bHasReplaySession)
	{
		RebuildSessionReplayView();
	}

	if (!SessionCompareOutput.IsEmpty())
	{
		SessionsScrollBox->AddSlot().Padding(0.f, 8.f, 0.f, 4.f)
		[
			SNew(SBorder)
			.BorderImage(CardBgBrush.Get())
			.Padding(8.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(SessionCompareOutput))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				.AutoWrapText(true)
			]
		];
	}
}

void SQuickWatchOverlay::RebuildSessionReplayView()
{
	if (!SessionReplayContentBox.IsValid() || !bHasReplaySession)
	{
		return;
	}
	SessionReplayContentBox->ClearChildren();

	struct FReplayedPropState
	{
		FString Value;
		double LastChangedSec = -10.0;
	};
	TMap<FString, FReplayedPropState> ReconstructedState;
	TArray<const FQuickWatchTimelineEvent*> RecentEvents;

	for (const FQuickWatchTimelineEvent& Ev : ReplaySession.TimelineEvents)
	{
		if (Ev.SessionRelativeSeconds > ReplayCursorSeconds + 0.0005)
		{
			continue;
		}

		RecentEvents.Add(&Ev);
		if (Ev.EventType == EQuickWatchTimelineEventType::VariableChange && !Ev.PropertyOrFunction.IsEmpty())
		{
			const FString Key = Ev.ObjectName.IsEmpty()
				? Ev.PropertyOrFunction
				: FString::Printf(TEXT("%s.%s"), *Ev.ObjectName, *Ev.PropertyOrFunction);
			FReplayedPropState& State = ReconstructedState.FindOrAdd(Key);
			State.Value = Ev.CurrentValue;
			State.LastChangedSec = Ev.SessionRelativeSeconds;
		}
	}

	SessionReplayContentBox->AddSlot().AutoHeight().Padding(2.f, 2.f, 2.f, 3.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("RECONSTRUCTED STATE AT %.2fs (%d tracked values)"), ReplayCursorSeconds, ReconstructedState.Num())))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
		.ColorAndOpacity(QuickWatchTheme::AccentCyan)
	];

	if (ReconstructedState.Num() == 0)
	{
		SessionReplayContentBox->AddSlot().AutoHeight().Padding(4.f, 2.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("No variable changes recorded up to this timestamp. Drag the slider right or click Next >.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
			.ColorAndOpacity(QuickWatchTheme::TextMuted)
		];
	}
	else
	{
		TArray<FString> Keys;
		ReconstructedState.GetKeys(Keys);
		Keys.Sort();
		int32 RowIdx = 0;
		for (const FString& Key : Keys)
		{
			const FReplayedPropState& St = ReconstructedState[Key];
			const bool bJustChanged = (ReplayCursorSeconds - St.LastChangedSec) <= 1.0;
			const FSlateBrush* RowBg = (RowIdx++ % 2 == 0) ? RowEvenBrush.Get() : RowOddBrush.Get();
			SessionReplayContentBox->AddSlot().AutoHeight().Padding(0.f, 1.f)
			[
				SNew(SBorder)
				.BorderImage(RowBg)
				.Padding(FMargin(6.f, 3.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.55f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Key))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
					+ SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(St.Value))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(bJustChanged ? QuickWatchTheme::AccentGreen : QuickWatchTheme::TextSecondary)
					]
				]
			];
		}
	}

	if (RecentEvents.Num() > 0)
	{
		SessionReplayContentBox->AddSlot().AutoHeight().Padding(2.f, 8.f, 2.f, 3.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("EVENTS UP TO %.2fs (showing latest 10 of %d)"), ReplayCursorSeconds, RecentEvents.Num())))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(QuickWatchTheme::AccentAmber)
		];

		const int32 StartIdx = FMath::Max(0, RecentEvents.Num() - 10);
		for (int32 Idx = RecentEvents.Num() - 1; Idx >= StartIdx; --Idx)
		{
			const FQuickWatchTimelineEvent* Ev = RecentEvents[Idx];
			const FString Line = !Ev->CurrentValue.IsEmpty()
				? FString::Printf(TEXT("[%.2fs] %s.%s: %s -> %s"), Ev->SessionRelativeSeconds, *Ev->ObjectName, *Ev->PropertyOrFunction, *Ev->PreviousValue, *Ev->CurrentValue)
				: FString::Printf(TEXT("[%.2fs] %s: %s"), Ev->SessionRelativeSeconds, *Ev->ObjectName, *Ev->Message);
			SessionReplayContentBox->AddSlot().AutoHeight().Padding(4.f, 1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Line))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(QuickWatchTheme::TextSecondary)
			];
		}
	}
}

// ============================================================================
// 7. SETTINGS & SELF-TELEMETRY TAB (Live Text_Lambda, Zero Flicker)
// ============================================================================

TSharedRef<SWidget> SQuickWatchOverlay::BuildSettingsTab()
{
	auto MakeStatRow = [this](const FString& Label, TFunction<FText()> ValueFn, FLinearColor ValueColor) -> TSharedRef<SWidget>
	{
		return SNew(SBorder)
			.BorderImage(RowEvenBrush.Get())
			.Padding(FMargin(8.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextSecondary)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda(MoveTemp(ValueFn))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(ValueColor)
				]
			];
	};

	auto MakeSettingField = [](const FString& Label, TSharedPtr<SEditableTextBox>& OutBox) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity(QuickWatchTheme::TextPrimary)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(100.f)
				[
					SAssignNew(OutBox, SEditableTextBox)
				]
			];
	};

	auto MakeHotkeyRow = [this](const FString& Label, EQuickWatchKeyBindTarget Target) -> TSharedRef<SWidget>
	{
		return SNew(SBorder)
			.BorderImage(RowEvenBrush.Get())
			.Padding(FMargin(8.f, 4.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(QuickWatchTheme::TextPrimary)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SBorder)
					.BorderImage(CardBgBrush.Get())
					.Padding(FMargin(8.f, 3.f))
					[
						SNew(STextBlock)
						.Text_Lambda([this, Target]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							if (!S) return FText::FromString(TEXT("—"));
							if (S->GetPendingKeyBindTarget() == Target)
							{
								return FText::FromString(TEXT("Press key/combo... (Esc)"));
							}
							const FQuickWatchSettings& Cfg = S->GetSettings();
							switch (Target)
							{
							case EQuickWatchKeyBindTarget::ToggleMenu:     return FText::FromString(Cfg.ToggleMenuKey.ToDisplayString());
							case EQuickWatchKeyBindTarget::ToggleCallouts: return FText::FromString(Cfg.ToggleCalloutsKey.ToDisplayString());
							case EQuickWatchKeyBindTarget::CycleFocus:     return FText::FromString(Cfg.CycleFocusKey.ToDisplayString());
							default: return FText::GetEmpty();
							}
						})
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
						.ColorAndOpacity_Lambda([this, Target]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							const bool bListening = (S && S->GetPendingKeyBindTarget() == Target);
							return FSlateColor(bListening ? QuickWatchTheme::AccentAmber : QuickWatchTheme::AccentCyan);
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SButton)
					.ButtonStyle(&NeutralBtnStyle)
					.ButtonColorAndOpacity_Lambda([this, Target]()
					{
						const UQuickWatchSubsystem* S = WeakSubsystem.Get();
						const bool bListening = (S && S->GetPendingKeyBindTarget() == Target);
						return FSlateColor(bListening ? QuickWatchTheme::BtnAmber : QuickWatchTheme::BtnActive);
					})
					.OnClicked_Lambda([this, Target]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							if (S->GetPendingKeyBindTarget() == Target)
							{
								S->CancelKeyBindCapture();
								SetStatusMessage(TEXT("Keybind capture cancelled."));
							}
							else
							{
								S->BeginKeyBindCapture(Target);
								SetStatusMessage(TEXT("Press any key or Ctrl/Shift/Alt combo (Esc to cancel)..."));
							}
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text_Lambda([this, Target]()
						{
							const UQuickWatchSubsystem* S = WeakSubsystem.Get();
							return FText::FromString((S && S->GetPendingKeyBindTarget() == Target) ? TEXT("Cancel") : TEXT("Bind Key"));
						})
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
						.ColorAndOpacity(QuickWatchTheme::TextPrimary)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeColorButton(TEXT("Clear"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this, Target]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							S->CancelKeyBindCapture();
							S->SetKeyBindChord(Target, FQuickWatchKeyChord(), true);
							SetStatusMessage(TEXT("Hotkey cleared and saved."));
						}
						return FReply::Handled();
					}))
				]
			];
	};

	TSharedRef<SWidget> Panel = SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(14.f, 0.f, 14.f, 8.f)
		[
			SNew(SVerticalBox)

			// Live Self-Performance Telemetry
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("SELF-PERFORMANCE TELEMETRY (LIVE)")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(QuickWatchTheme::AccentCyan)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)
			[
				MakeStatRow(TEXT("Capture Overhead (Last / Avg / Max)"), [this]()
				{
					if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						const FQuickWatchPerfStats& P = S->GetPerfStats();
						return FText::FromString(FString::Printf(TEXT("%.3f ms / %.3f ms / %.3f ms"), P.LastCaptureTimeMs, P.AvgCaptureTimeMs, P.MaxCaptureTimeMs));
					}
					return FText::FromString(TEXT("0.000 ms"));
				}, QuickWatchTheme::AccentGreen)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)
			[
				MakeStatRow(TEXT("Estimated Memory Usage"), [this]()
				{
					if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						return FText::FromString(FString::Printf(TEXT("%.2f KB"), S->GetPerfStats().EstimatedMemoryBytes / 1024.0));
					}
					return FText::FromString(TEXT("0.00 KB"));
				}, QuickWatchTheme::TextPrimary)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)
			[
				MakeStatRow(TEXT("Timeline Events (Captured / Dropped)"), [this]()
				{
					if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						const FQuickWatchPerfStats& P = S->GetPerfStats();
						return FText::FromString(FString::Printf(TEXT("%llu captured / %llu dropped"),
							static_cast<unsigned long long>(P.TotalEventsCaptured),
							static_cast<unsigned long long>(P.TotalEventsDropped)));
					}
					return FText::FromString(TEXT("0 / 0"));
				}, QuickWatchTheme::TextPrimary)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f)
			[
				MakeStatRow(TEXT("Active Watches / Watchpoints / Func Monitors"), [this]()
				{
					if (const UQuickWatchSubsystem* S = WeakSubsystem.Get())
					{
						return FText::FromString(FString::Printf(TEXT("%d watches / %d rules / %d monitors"),
							S->GetWatchedProperties().Num(), S->GetWatchpointRules().Num(), S->GetFunctionMonitors().Num()));
					}
					return FText::FromString(TEXT("0 / 0 / 0"));
				}, QuickWatchTheme::AccentCyan)
			]

			// Hotkeys & Key Combinations Section
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 6.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("HOTKEYS & KEY COMBINATIONS (Any Key or Ctrl/Shift/Alt + Key)")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(QuickWatchTheme::AccentViolet)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f) [ MakeHotkeyRow(TEXT("Toggle QuickWatch Suite"), EQuickWatchKeyBindTarget::ToggleMenu) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f) [ MakeHotkeyRow(TEXT("Toggle 3D World Callouts"), EQuickWatchKeyBindTarget::ToggleCallouts) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f) [ MakeHotkeyRow(TEXT("Cycle Focused Actor"), EQuickWatchKeyBindTarget::CycleFocus) ]

			// Configuration Section
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 6.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("CONFIGURATION (Config/QuickWatch/Settings.json)")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(QuickWatchTheme::AccentAmber)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeSettingField(TEXT("Sampling Frequency (Hz, 1-60)"), SettingsSampleHzBox) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeSettingField(TEXT("Numeric Decimal Precision (0-6)"), SettingsPrecisionBox) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeSettingField(TEXT("Max Timeline Events (100-50000)"), SettingsMaxTimelineBox) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeSettingField(TEXT("Max Graph Samples (30-5000)"), SettingsMaxGraphBox) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeSettingField(TEXT("Overlay Font Size (8-18)"), SettingsFontSizeBox) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					MakeColorButton(TEXT("Apply & Save"), QuickWatchTheme::BtnPinned, FOnClicked::CreateLambda([this]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							FQuickWatchSettings NewSettings = S->GetSettings();
							if (SettingsSampleHzBox.IsValid()) NewSettings.SamplingHz = FCString::Atof(*SettingsSampleHzBox->GetText().ToString());
							if (SettingsPrecisionBox.IsValid()) NewSettings.NumericPrecision = FCString::Atoi(*SettingsPrecisionBox->GetText().ToString());
							if (SettingsMaxTimelineBox.IsValid()) NewSettings.MaxTimelineEvents = FCString::Atoi(*SettingsMaxTimelineBox->GetText().ToString());
							if (SettingsMaxGraphBox.IsValid()) NewSettings.MaxGraphSamples = FCString::Atoi(*SettingsMaxGraphBox->GetText().ToString());
							if (SettingsFontSizeBox.IsValid()) NewSettings.OverlayConfig.FontSize = FCString::Atoi(*SettingsFontSizeBox->GetText().ToString());
							S->ApplySettings(NewSettings, true);
							SyncSettingsInputs();
							SetStatusMessage(TEXT("Settings saved to Config/QuickWatch/Settings.json."));
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					MakeColorButton(TEXT("Reset Defaults"), QuickWatchTheme::BtnDefault, FOnClicked::CreateLambda([this]()
					{
						if (UQuickWatchSubsystem* S = WeakSubsystem.Get())
						{
							S->ResetSettingsToDefaults(true);
							SyncSettingsInputs();
							SetStatusMessage(TEXT("Settings reset to defaults."));
						}
						return FReply::Handled();
					}))
				]
			]
		];

	SyncSettingsInputs();
	return Panel;
}

void SQuickWatchOverlay::SyncSettingsInputs()
{
	const UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub)
	{
		return;
	}
	const FQuickWatchSettings& S = Sub->GetSettings();
	if (SettingsSampleHzBox.IsValid()) SettingsSampleHzBox->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), S.SamplingHz)));
	if (SettingsPrecisionBox.IsValid()) SettingsPrecisionBox->SetText(FText::FromString(FString::FromInt(S.NumericPrecision)));
	if (SettingsMaxTimelineBox.IsValid()) SettingsMaxTimelineBox->SetText(FText::FromString(FString::FromInt(S.MaxTimelineEvents)));
	if (SettingsMaxGraphBox.IsValid()) SettingsMaxGraphBox->SetText(FText::FromString(FString::FromInt(S.MaxGraphSamples)));
	if (SettingsFontSizeBox.IsValid()) SettingsFontSizeBox->SetText(FText::FromString(FString::FromInt(S.OverlayConfig.FontSize)));
}

#endif
