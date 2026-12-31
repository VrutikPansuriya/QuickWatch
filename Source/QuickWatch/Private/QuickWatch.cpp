// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatch.h"

#if WITH_EDITOR
#include "Brushes/SlateColorBrush.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Docking/TabManager.h"
#include "QuickWatchSession.h"
#include "QuickWatchSubsystem.h"
#include "QuickWatchTheme.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"
#endif

#define LOCTEXT_NAMESPACE "FQuickWatchModule"

#if WITH_EDITOR

namespace
{
	static const FName QuickWatchTabName(TEXT("QuickWatchTab"));

	static UQuickWatchSubsystem* FindActiveQuickWatchSubsystem()
	{
		if (!GEngine)
		{
			return nullptr;
		}

		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType == EWorldType::PIE && World != nullptr && !World->bIsTearingDown)
			{
				if (UQuickWatchSubsystem* Sub = World->GetSubsystem<UQuickWatchSubsystem>())
				{
					if (IsValid(Sub) && !Sub->IsDeinitializing())
					{
						return Sub;
					}
				}
			}
		}

		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType == EWorldType::Game && World != nullptr && !World->bIsTearingDown)
			{
				if (UQuickWatchSubsystem* Sub = World->GetSubsystem<UQuickWatchSubsystem>())
				{
					if (IsValid(Sub) && !Sub->IsDeinitializing())
					{
						return Sub;
					}
				}
			}
		}

		return nullptr;
	}

	class SQuickWatchEditorTabHost;
	static TWeakPtr<SQuickWatchEditorTabHost> GActiveQuickWatchTabHost;

	class SQuickWatchEditorTabHost : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SQuickWatchEditorTabHost) {}
		SLATE_END_ARGS()

		~SQuickWatchEditorTabHost()
		{
			// Always release hosted child content BEFORE releasing AttachedOverlayKeeper so
			// SQuickWatchOverlay's brushes and lambdas stay alive during Slate child teardown.
			if (ContentContainer.IsValid())
			{
				ContentContainer->SetContent(SNullWidget::NullWidget);
			}
			AttachedSubsystem.Reset();
			AttachedOverlayKeeper.Reset();
		}

		void Construct(const FArguments& InArgs)
		{
			PanelBgBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::PanelBg);
			CardBgBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::CardBg);
			BorderBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::BorderColor);
			VioletBeamBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::AccentViolet);
			CyanBeamBrush = MakeShared<FSlateColorBrush>(QuickWatchTheme::AccentCyan);

			ChildSlot
			[
				SAssignNew(ContentContainer, SBox)
				[
					BuildStandbyWidget()
				]
			];

			TryAttachActiveSubsystem();
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			TryAttachActiveSubsystem();
		}

		void AttachToSubsystem(UQuickWatchSubsystem* Subsystem)
		{
			if (!Subsystem || !IsValid(Subsystem) || Subsystem->IsDeinitializing())
			{
				return;
			}
			TryAttachSpecificSubsystem(Subsystem);
		}

		void DetachFromSubsystem(UQuickWatchSubsystem* Subsystem)
		{
			if (Subsystem != nullptr && AttachedSubsystem.Get() != Subsystem && !AttachedOverlayKeeper.IsValid())
			{
				return;
			}

			// Swap back to Standby FIRST while AttachedOverlayKeeper still keeps SQuickWatchOverlay alive.
			if (ContentContainer.IsValid())
			{
				SwapContentCleanly(BuildStandbyWidget());
			}
			AttachedSubsystem.Reset();
			AttachedOverlayKeeper.Reset();
		}

		void NotifyTabClosed()
		{
			if (UQuickWatchSubsystem* Sub = AttachedSubsystem.Get())
			{
				if (IsValid(Sub) && !Sub->IsDeinitializing())
				{
					Sub->NotifyEditorTabVisibilityChanged(false);
				}
			}
			if (ContentContainer.IsValid())
			{
				ContentContainer->SetContent(SNullWidget::NullWidget);
			}
			AttachedSubsystem.Reset();
			AttachedOverlayKeeper.Reset();
		}

	private:
		void SwapContentCleanly(const TSharedRef<SWidget>& NewContent)
		{
			if (!ContentContainer.IsValid())
			{
				return;
			}

			ContentContainer->SetContent(NewContent);

			// Force an immediate SlatePrepass + Layout invalidation on the newly swapped widget tree
			// so all dynamic Visibility attributes and desired sizes resolve BEFORE the next Paint pass
			// (prevents 1-frame overlapping/garbled layout jitter when attaching on PIE start).
			const float CachedScale = GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale();
			const float SafeScale = (CachedScale > KINDA_SMALL_NUMBER) ? CachedScale : 1.0f;
			ContentContainer->SlatePrepass(SafeScale);
			ContentContainer->Invalidate(EInvalidateWidgetReason::Layout);
		}

		void TryAttachActiveSubsystem()
		{
			TryAttachSpecificSubsystem(FindActiveQuickWatchSubsystem());
		}

		void TryAttachSpecificSubsystem(UQuickWatchSubsystem* ActiveSub)
		{
			if (ActiveSub == AttachedSubsystem.Get())
			{
				return;
			}

			if (!ContentContainer.IsValid())
			{
				AttachedSubsystem = ActiveSub;
				return;
			}

			if (ActiveSub)
			{
				TSharedPtr<SWidget> SuiteContent = ActiveSub->GetOrCreateDebugSuiteContent();
				TSharedPtr<SWidget> OverlayKeeper = ActiveSub->GetOverlayLifetimeHandle();
				if (SuiteContent.IsValid() && OverlayKeeper.IsValid())
				{
					// Keep previous OverlayKeeper alive until SetContent finishes swapping out old children
					TSharedPtr<SWidget> PreviousKeeper = MoveTemp(AttachedOverlayKeeper);
					AttachedOverlayKeeper = MoveTemp(OverlayKeeper);
					AttachedSubsystem = ActiveSub;
					SwapContentCleanly(SuiteContent.ToSharedRef());
					PreviousKeeper.Reset();
					ActiveSub->NotifyEditorTabVisibilityChanged(true);
					return;
				}
			}

			// Detaching to Standby: swap widget content BEFORE releasing AttachedOverlayKeeper
			SwapContentCleanly(BuildStandbyWidget());
			AttachedSubsystem.Reset();
			AttachedOverlayKeeper.Reset();
		}

		TSharedRef<SWidget> BuildStandbyWidget()
		{
			FQuickWatchSettings DiskSettings;
			QuickWatchSession::LoadSettings(DiskSettings);
			const FString HotkeySummary = FString::Printf(
				TEXT("Toggle Suite: %s   •   3D Callouts: %s   •   Cycle Focus: %s"),
				*DiskSettings.ToggleMenuKey.ToDisplayString(),
				*DiskSettings.ToggleCalloutsKey.ToDisplayString(),
				*DiskSettings.CycleFocusKey.ToDisplayString()
			);

			return SNew(SBorder)
				.BorderImage(PanelBgBrush.Get())
				.Padding(0.f)
				[
					SNew(SVerticalBox)

					// Dual-tone futuristic top energy beam
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(0.55f)
						[
							SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(VioletBeamBrush.Get()) ]
						]
						+ SHorizontalBox::Slot().FillWidth(0.45f)
						[
							SNew(SBox).HeightOverride(2.f) [ SNew(SBorder).BorderImage(CyanBeamBrush.Get()) ]
						]
					]

					// Centered Standby Deck
					+ SVerticalBox::Slot()
					.FillHeight(1.f)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(24.f)
					[
						SNew(SBorder)
						.BorderImage(BorderBrush.Get())
						.Padding(1.f)
						[
							SNew(SBorder)
							.BorderImage(CardBgBrush.Get())
							.Padding(FMargin(28.f, 22.f))
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)
								[
									SNew(SBorder)
									.BorderImage(VioletBeamBrush.Get())
									.Padding(FMargin(12.f, 4.f))
									[
										SNew(STextBlock)
										.Text(FText::FromString(TEXT("QUICKWATCH")))
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
										.ColorAndOpacity(QuickWatchTheme::TextPrimary)
									]
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("STANDBY")))
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
									.ColorAndOpacity(QuickWatchTheme::AccentCyan)
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 14.f)
								[
									SNew(STextBlock)
									.Text(FText::FromString(TEXT("Press Play (PIE) to automatically attach live actors, variables, graphs, timeline & network inspection.")))
									.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
									.ColorAndOpacity(QuickWatchTheme::TextSecondary)
									.Justification(ETextJustify::Center)
									.AutoWrapText(true)
									.WrapTextAt(440.f)
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
								[
									SNew(STextBlock)
									.Text(FText::FromString(HotkeySummary))
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
									.ColorAndOpacity(QuickWatchTheme::AccentAmber)
								]
							]
						]
					]
				];
		}

		TWeakObjectPtr<UQuickWatchSubsystem> AttachedSubsystem;
		TSharedPtr<SWidget> AttachedOverlayKeeper;
		TSharedPtr<SBox> ContentContainer;
		TSharedPtr<FSlateColorBrush> PanelBgBrush;
		TSharedPtr<FSlateColorBrush> CardBgBrush;
		TSharedPtr<FSlateColorBrush> BorderBrush;
		TSharedPtr<FSlateColorBrush> VioletBeamBrush;
		TSharedPtr<FSlateColorBrush> CyanBeamBrush;
	};
}

bool FQuickWatchModule::IsQuickWatchTabOpen()
{
	return FGlobalTabmanager::Get()->FindExistingLiveTab(QuickWatchTabName).IsValid();
}

void FQuickWatchModule::OpenQuickWatchTab()
{
	FGlobalTabmanager::Get()->TryInvokeTab(QuickWatchTabName);
}

void FQuickWatchModule::CloseQuickWatchTab()
{
	if (TSharedPtr<SDockTab> ExistingTab = FGlobalTabmanager::Get()->FindExistingLiveTab(QuickWatchTabName))
	{
		ExistingTab->RequestCloseTab();
	}
}

void FQuickWatchModule::ToggleQuickWatchTab()
{
	if (IsQuickWatchTabOpen())
	{
		CloseQuickWatchTab();
	}
	else
	{
		OpenQuickWatchTab();
	}
}

void FQuickWatchModule::AttachToSubsystem(UQuickWatchSubsystem* Subsystem)
{
	if (TSharedPtr<SQuickWatchEditorTabHost> Pinned = GActiveQuickWatchTabHost.Pin())
	{
		Pinned->AttachToSubsystem(Subsystem);
	}
}

void FQuickWatchModule::DetachFromSubsystem(UQuickWatchSubsystem* Subsystem)
{
	if (TSharedPtr<SQuickWatchEditorTabHost> Pinned = GActiveQuickWatchTabHost.Pin())
	{
		Pinned->DetachFromSubsystem(Subsystem);
	}
}

TSharedRef<SDockTab> FQuickWatchModule::OnSpawnQuickWatchTab(const FSpawnTabArgs& SpawnTabArgs)
{
	TSharedRef<SQuickWatchEditorTabHost> HostWidget = SNew(SQuickWatchEditorTabHost);
	GActiveQuickWatchTabHost = HostWidget;
	TWeakPtr<SQuickWatchEditorTabHost> WeakHost = HostWidget;

	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		.OnTabClosed_Lambda([WeakHost](TSharedRef<SDockTab>)
		{
			if (TSharedPtr<SQuickWatchEditorTabHost> Pinned = WeakHost.Pin())
			{
				Pinned->NotifyTabClosed();
			}
			if (GActiveQuickWatchTabHost == WeakHost)
			{
				GActiveQuickWatchTabHost.Reset();
			}
		})
		[
			HostWidget
		];
}

void FQuickWatchModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	// 1. Play Toolbar Button right beside Play (just like PerfDoctor)
	if (UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar"))
	{
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("Play");
		Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			"QuickWatchToolbarBtn",
			FUIAction(
				FExecuteAction::CreateStatic(&FQuickWatchModule::ToggleQuickWatchTab),
				FCanExecuteAction(),
				FIsActionChecked::CreateStatic(&FQuickWatchModule::IsQuickWatchTabOpen)
			),
			LOCTEXT("QuickWatchToolbarLabel", "QuickWatch"),
			LOCTEXT("QuickWatchToolbarTooltip", "Toggle QuickWatch."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"),
			EUserInterfaceActionType::ToggleButton
		));
	}

	// 2. Tools Menu Entry (Tools -> QuickWatch)
	if (UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools"))
	{
		FToolMenuSection& Section = ToolsMenu->FindOrAddSection("QuickWatch", LOCTEXT("QuickWatchToolsSection", "QuickWatch"));
		Section.AddMenuEntry(
			"QuickWatchOpenSuite",
			LOCTEXT("QuickWatchToolsLabel", "QuickWatch"),
			LOCTEXT("QuickWatchToolsTooltip", "Toggle QuickWatch."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"),
			FUIAction(
				FExecuteAction::CreateStatic(&FQuickWatchModule::ToggleQuickWatchTab),
				FCanExecuteAction(),
				FIsActionChecked::CreateStatic(&FQuickWatchModule::IsQuickWatchTabOpen)
			),
			EUserInterfaceActionType::ToggleButton
		);
	}
}

#endif // WITH_EDITOR

void FQuickWatchModule::StartupModule()
{
#if WITH_EDITOR
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		QuickWatchTabName,
		FOnSpawnTab::CreateRaw(this, &FQuickWatchModule::OnSpawnQuickWatchTab)
	)
	.SetDisplayName(LOCTEXT("QuickWatchTabTitle", "QuickWatch"))
	.SetTooltipText(LOCTEXT("QuickWatchTabTooltip", "Open QuickWatch."))
	.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"))
	.SetMenuType(ETabSpawnerMenuType::Hidden);

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FQuickWatchModule::RegisterMenus)
	);
#endif
}

void FQuickWatchModule::ShutdownModule()
{
#if WITH_EDITOR
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(QuickWatchTabName);
#endif
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FQuickWatchModule, QuickWatch)
