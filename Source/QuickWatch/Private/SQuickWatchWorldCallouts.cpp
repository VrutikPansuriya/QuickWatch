// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "SQuickWatchWorldCallouts.h"

#if !UE_BUILD_SHIPPING

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "QuickWatchReflection.h"
#include "QuickWatchSubsystem.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

namespace QuickWatchCalloutStyle
{
	static const FLinearColor BoxBg        (0.05f, 0.06f, 0.09f, 0.88f);
	static const FLinearColor BoxBgFocused (0.07f, 0.10f, 0.16f, 0.94f);
	static const FLinearColor BoxBorder    (0.24f, 0.30f, 0.42f, 0.90f);
	static const FLinearColor AccentCyan   (0.32f, 0.84f, 1.00f, 1.00f);
	static const FLinearColor AccentGreen  (0.35f, 0.96f, 0.58f, 1.00f);
	static const FLinearColor AccentRed    (1.00f, 0.35f, 0.35f, 1.00f);
	static const FLinearColor TextPrimary  (0.95f, 0.97f, 1.00f, 1.00f);

	static constexpr double ChangeFlashDuration   = 1.2;
	static constexpr double QuietWakeDuration     = 1.5;
	static constexpr double MaxCalloutDistance    = 8000.0;
	static constexpr double MaxCalloutDistanceSq  = MaxCalloutDistance * MaxCalloutDistance;
	static constexpr int32  MaxFormattedLineChars = 56;
}

static FString FormatCalloutLine(const FString& Label, const FString& Value)
{
	FString Line = FString::Printf(TEXT("%s: %s"), *Label, *Value);
	if (Line.Len() > QuickWatchCalloutStyle::MaxFormattedLineChars)
	{
		Line = Line.Left(QuickWatchCalloutStyle::MaxFormattedLineChars - 3) + TEXT("...");
	}
	return Line;
}

static FVector ComputeActorHeadAnchor(const AActor* Actor)
{
	const FVector ActorLoc = Actor->GetActorLocation();

	// 1. Prefer the character/pawn's actual head bone or socket on a visible SkeletalMeshComponent
	//    (tracks crouching, jumping, vaulting, climbing, and Mover pawns accurately).
	static const FName HeadSocketCandidates[] = {
		FName(TEXT("head")),
		FName(TEXT("Head")),
		FName(TEXT("neck_01")),
		FName(TEXT("Neck"))
	};

	TArray<USkeletalMeshComponent*, TInlineAllocator<4>> SkelMeshes;
	Actor->GetComponents<USkeletalMeshComponent>(SkelMeshes);
	for (const USkeletalMeshComponent* SkelMesh : SkelMeshes)
	{
		if (!IsValid(SkelMesh) || !SkelMesh->IsVisible() || !SkelMesh->GetSkeletalMeshAsset())
		{
			continue;
		}
		for (const FName& SocketName : HeadSocketCandidates)
		{
			if (SkelMesh->DoesSocketExist(SocketName))
			{
				const FVector HeadLoc = SkelMesh->GetSocketLocation(SocketName);
				// Ignore detached/origin preview meshes far from the actor's root
				if (FVector::DistSquared(HeadLoc, ActorLoc) <= (400.0 * 400.0))
				{
					return HeadLoc + FVector(0.0, 0.0, 32.0);
				}
			}
		}
	}

	// 2. Next prefer UCapsuleComponent (covers ACharacter and APawn Mover characters without a head bone)
	if (const UCapsuleComponent* Capsule = Actor->FindComponentByClass<UCapsuleComponent>())
	{
		return Capsule->GetComponentLocation() + FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight() + 24.0);
	}

	// 3. Fallback for props/vehicles/generic actors: colliding components ONLY
	//    (ignores PostProcess, Niagara FX, Splines, Frustums, Cameras, Widgets that can pull bounds to 0,0,0).
	FVector Origin = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
	Actor->GetActorBounds(true, Origin, Extent);

	const bool bBoundsValid = !Extent.IsNearlyZero()
		&& Extent.Z <= 600.0
		&& FVector::DistSquared(Origin, ActorLoc) <= (500.0 * 500.0);

	return bBoundsValid
		? (Origin + FVector(0.0, 0.0, Extent.Z + 22.0))
		: (ActorLoc + FVector(0.0, 0.0, 95.0));
}

void SQuickWatchWorldCallouts::Construct(const FArguments& InArgs)
{
	WeakSubsystem = InArgs._Subsystem;

	// Cache fonts & brush once instead of looking them up every frame in OnPaint
	HeaderFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	BodyFont   = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));

	// Ensure Slate Global Invalidation repaints world-projected callouts every frame as camera/actors move
	ForceVolatile(true);
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SQuickWatchWorldCallouts::OnPaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	UQuickWatchSubsystem* Sub = WeakSubsystem.Get();
	if (!Sub || !WhiteBrush)
	{
		return LayerId;
	}

	const bool bDrawCallouts = Sub->AreWorldCalloutsEnabled() && Sub->HasActiveCallouts();
	const bool bDrawAimPick = Sub->IsAimPickActive();
	if (!bDrawCallouts && !bDrawAimPick)
	{
		return LayerId;
	}

	UWorld* World = Sub->GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!World || !PC || !Viewport || !FSlateApplication::IsInitialized())
	{
		return LayerId;
	}

	FVector2D ViewportSize(0.0, 0.0);
	Viewport->GetViewportSize(ViewportSize);
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	if (ViewportSize.X <= 1.0 || ViewportSize.Y <= 1.0 || LocalSize.X <= 1.0 || LocalSize.Y <= 1.0)
	{
		return LayerId;
	}

	const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2D PixelToLocal(LocalSize.X / ViewportSize.X, LocalSize.Y / ViewportSize.Y);

	const TArray<TWeakObjectPtr<AActor>>& CachedActors = Sub->GetCachedCalloutActors();

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);

	const double Now = FPlatformTime::Seconds();
	const double SampleInterval = Sub->GetSampleInterval();
	const bool bQuietMode = Sub->IsCalloutQuietMode();
	const bool bFrozen = Sub->IsFrozen();
	AActor* FocusedActor = Sub->GetFocusedCalloutActor();

	// FontMeasure and PixelToLocal initialized above for both Callouts and Aim Picker

	const auto& ActorRules    = Sub->GetActorCalloutRules();
	const auto& ClassRules    = Sub->GetClassCalloutRules();
	const auto& PushedValsMap = Sub->GetActorCalloutValues();
	const auto& ProblemsMap   = Sub->GetActorCalloutProblems();
	auto& RuntimeStatesMap    = Sub->GetCalloutRuntimeStates();

	struct FCalloutLine
	{
		FString Text;
		FLinearColor Color;
	};

	struct FCalloutCard
	{
		uint32 UniqueId = 0;
		double DistSq = 0.0;
		bool bFocused = false;
		bool bHasProblem = false;
		FString Header;
		TArray<FCalloutLine, TInlineAllocator<8>> Lines;
		FVector2D AnchorLocal = FVector2D::ZeroVector;
		FVector2D BoxPos = FVector2D::ZeroVector;
		FVector2D BoxSize = FVector2D::ZeroVector;
	};

	TArray<FCalloutCard> Cards;
	Cards.Reserve(CachedActors.Num());

	if (bDrawCallouts)
	for (const TWeakObjectPtr<AActor>& WeakActor : CachedActors)
	{
		AActor* Actor = WeakActor.Get();
		if (!IsValid(Actor))
		{
			continue;
		}

		// Coarse distance cull before calling GetActorBounds or touching reflection
		const FVector ActorLoc = Actor->GetActorLocation();
		const double CoarseDistSq = FVector::DistSquared(CamLoc, ActorLoc);
		if (CoarseDistSq > QuickWatchCalloutStyle::MaxCalloutDistanceSq)
		{
			continue;
		}

		const FVector AnchorWorld = ComputeActorHeadAnchor(Actor);

		FVector2D ScreenPos;
		if (!PC->ProjectWorldLocationToScreen(AnchorWorld, ScreenPos, true))
		{
			continue;
		}

		// Screen-space cull before evaluating any properties
		if (ScreenPos.X < -200.0 || ScreenPos.X > ViewportSize.X + 200.0 ||
		    ScreenPos.Y < -200.0 || ScreenPos.Y > ViewportSize.Y + 200.0)
		{
			continue;
		}

		FCalloutCard Card;
		Card.UniqueId = Actor->GetUniqueID();
		Card.DistSq = CoarseDistSq;
		Card.bFocused = (Actor == FocusedActor);
		Card.Header = Actor->GetActorNameOrLabel();
		Card.AnchorLocal = FVector2D(ScreenPos.X * PixelToLocal.X, ScreenPos.Y * PixelToLocal.Y);

		const FObjectKey ActorKey(Actor);
		TMap<FName, FQuickWatchCalloutRuntimeState>& ActorStates = RuntimeStatesMap.FindOrAdd(ActorKey);
		TArray<FName, TInlineAllocator<12>> AddedPaths;

		// 1. Red Problems (always visible even when unfocused in Quiet Mode)
		if (const TMap<FName, FQuickWatchActorProblem>* Probs = ProblemsMap.Find(ActorKey))
		{
			for (const TPair<FName, FQuickWatchActorProblem>& P : *Probs)
			{
				Card.bHasProblem = true;
				FString Msg = FString::Printf(TEXT("! %s"), *P.Value.Message);
				if (Msg.Len() > QuickWatchCalloutStyle::MaxFormattedLineChars)
				{
					Msg = Msg.Left(QuickWatchCalloutStyle::MaxFormattedLineChars - 3) + TEXT("...");
				}
				Card.Lines.Add({ MoveTemp(Msg), QuickWatchCalloutStyle::AccentRed });
			}
		}

		auto EvaluatePropertyRule = [&](FName Path, TArrayView<const FString> PathSegments, const FString& Label)
		{
			if (AddedPaths.Contains(Path))
			{
				return;
			}
			AddedPaths.Add(Path);

			FQuickWatchCalloutRuntimeState& State = ActorStates.FindOrAdd(Path);
			if (!State.bInitialized || (!bFrozen && Now >= State.NextSampleTime))
			{
				const FString Val = QuickWatchReflection::ReadValueBySegments(Actor, PathSegments);
				if (!State.bInitialized || Val != State.LastValue)
				{
					if (State.bInitialized)
					{
						State.LastChangedTime = Now;
					}
					State.LastValue = Val;
					State.FormattedLine = FormatCalloutLine(Label, Val);
				}
				State.NextSampleTime = Now + SampleInterval;
				State.bInitialized = true;
			}

			const double SinceChange = Now - State.LastChangedTime;
			const bool bShowLine = Card.bFocused || !bQuietMode || (SinceChange < QuickWatchCalloutStyle::QuietWakeDuration);
			if (!bShowLine)
			{
				return;
			}

			const float FlashAlpha = FMath::Clamp(
				1.0f - static_cast<float>(SinceChange / QuickWatchCalloutStyle::ChangeFlashDuration),
				0.0f,
				1.0f
			);
			const FLinearColor LineColor = FMath::Lerp(QuickWatchCalloutStyle::TextPrimary, QuickWatchCalloutStyle::AccentGreen, FlashAlpha);
			Card.Lines.Add({ State.FormattedLine, LineColor });
		};

		// 2. Per-Actor Property Rules
		for (const FQuickWatchActorCalloutRule& Rule : ActorRules)
		{
			if (Rule.TargetActor.Get() == Actor)
			{
				EvaluatePropertyRule(Rule.PropertyPath, Rule.PathSegments, Rule.DisplayLabel);
			}
		}

		// 3. Class-Wide Property Rules
		for (const FQuickWatchClassCalloutRule& Rule : ClassRules)
		{
			if (UClass* TargetCls = Rule.TargetClass.Get())
			{
				if (Actor->IsA(TargetCls))
				{
					EvaluatePropertyRule(Rule.PropertyPath, Rule.PathSegments, Rule.DisplayLabel);
				}
			}
		}

		// 4. Pushed Computed Values (SetActorCalloutValue)
		if (const TMap<FName, FQuickWatchActorValue>* Vals = PushedValsMap.Find(ActorKey))
		{
			for (const TPair<FName, FQuickWatchActorValue>& V : *Vals)
			{
				const double SinceChange = Now - V.Value.LastChangedTime;
				const bool bShowLine = Card.bFocused || !bQuietMode || (SinceChange < QuickWatchCalloutStyle::QuietWakeDuration);
				if (!bShowLine)
				{
					continue;
				}

				const float FlashAlpha = FMath::Clamp(
					1.0f - static_cast<float>(SinceChange / QuickWatchCalloutStyle::ChangeFlashDuration),
					0.0f,
					1.0f
				);
				const FLinearColor LineColor = FMath::Lerp(QuickWatchCalloutStyle::TextPrimary, QuickWatchCalloutStyle::AccentCyan, FlashAlpha);
				Card.Lines.Add({ FormatCalloutLine(V.Key.ToString(), V.Value.Value), LineColor });
			}
		}

		// Measure Card Dimensions
		constexpr double PadX = 8.0;
		constexpr double PadY = 5.0;
		constexpr double RowHeight = 15.0;

		const FVector2D HeaderSize = FontMeasure->Measure(Card.Header, HeaderFont);
		double MaxW = FMath::Max(72.0, static_cast<double>(HeaderSize.X));
		for (const FCalloutLine& Line : Card.Lines)
		{
			const FVector2D LineSize = FontMeasure->Measure(Line.Text, BodyFont);
			MaxW = FMath::Max(MaxW, static_cast<double>(LineSize.X));
		}

		const double BoxW = FMath::Min(MaxW + PadX * 2.0, 360.0);
		const double BoxH = PadY * 2.0 + 16.0 + (Card.Lines.Num() * RowHeight) + (Card.Lines.Num() > 0 ? 3.0 : 0.0);
		Card.BoxSize = FVector2D(BoxW, BoxH);

		// Preferred position directly above head anchor
		Card.BoxPos = FVector2D(Card.AnchorLocal.X - BoxW * 0.5, Card.AnchorLocal.Y - BoxH - 26.0);
		Cards.Add(MoveTemp(Card));
	}

	if (Cards.Num() == 0 && !bDrawAimPick)
	{
		return LayerId;
	}

	// Deterministic Sort: Focused actor first, then closest to camera, then UniqueID (prevents jitter)
	Cards.Sort([](const FCalloutCard& A, const FCalloutCard& B)
	{
		if (A.bFocused != B.bFocused) return A.bFocused;
		if (!FMath::IsNearlyEqual(A.DistSq, B.DistSq, 1.0)) return A.DistSq < B.DistSq;
		return A.UniqueId < B.UniqueId;
	});

	// Overlap Resolution & Screen Clamping
	constexpr double Margin = 12.0;
	constexpr double Gap = 6.0;

	auto ClampCard = [&](FCalloutCard& C)
	{
		C.BoxPos.X = FMath::Clamp(C.BoxPos.X, Margin, FMath::Max(Margin, LocalSize.X - C.BoxSize.X - Margin));
		C.BoxPos.Y = FMath::Clamp(C.BoxPos.Y, Margin, FMath::Max(Margin, LocalSize.Y - C.BoxSize.Y - Margin));
	};

	auto Overlaps = [](const FCalloutCard& A, const FCalloutCard& B) -> bool
	{
		return A.BoxPos.X < (B.BoxPos.X + B.BoxSize.X + Gap) &&
		       (A.BoxPos.X + A.BoxSize.X + Gap) > B.BoxPos.X &&
		       A.BoxPos.Y < (B.BoxPos.Y + B.BoxSize.Y + Gap) &&
		       (A.BoxPos.Y + A.BoxSize.Y + Gap) > B.BoxPos.Y;
	};

	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		ClampCard(Cards[i]);

		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			bool bMoved = false;
			for (int32 j = 0; j < i; ++j)
			{
				if (Overlaps(Cards[i], Cards[j]))
				{
					const double UpY = Cards[j].BoxPos.Y - Cards[i].BoxSize.Y - Gap;
					if (UpY >= Margin)
					{
						Cards[i].BoxPos.Y = UpY;
					}
					else
					{
						const bool bGoRight = (Cards[i].AnchorLocal.X >= Cards[j].AnchorLocal.X);
						Cards[i].BoxPos.X = bGoRight
							? (Cards[j].BoxPos.X + Cards[j].BoxSize.X + Gap)
							: (Cards[j].BoxPos.X - Cards[i].BoxSize.X - Gap);
					}
					ClampCard(Cards[i]);
					bMoved = true;
				}
			}
			if (!bMoved) break;
		}
	}

	// Single reusable 2-point buffer for leader lines
	TArray<FVector2f> LinePts;
	LinePts.SetNumUninitialized(2);

	// Render Back-to-Front so Focused & Closest cards draw on top
	for (int32 i = Cards.Num() - 1; i >= 0; --i)
	{
		const FCalloutCard& C = Cards[i];
		const FLinearColor AccentColor = C.bHasProblem
			? QuickWatchCalloutStyle::AccentRed
			: (C.bFocused ? QuickWatchCalloutStyle::AccentCyan : QuickWatchCalloutStyle::BoxBorder);

		// 1. Leader Line from box bottom center to head anchor
		LinePts[0] = FVector2f(
			static_cast<float>(C.BoxPos.X + C.BoxSize.X * 0.5),
			static_cast<float>(C.BoxPos.Y + C.BoxSize.Y)
		);
		LinePts[1] = FVector2f(static_cast<float>(C.AnchorLocal.X), static_cast<float>(C.AnchorLocal.Y));

		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(),
			LinePts,
			ESlateDrawEffect::None,
			AccentColor.CopyWithNewOpacity(0.85f),
			true,
			C.bFocused ? 1.75f : 1.15f
		);

		// 2. Anchor Dot above actor head
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(6.f, 6.f),
				FSlateLayoutTransform(FVector2f(LinePts[1].X - 3.f, LinePts[1].Y - 3.f))
			),
			WhiteBrush,
			ESlateDrawEffect::None,
			AccentColor
		);

		// 3. Card Border & Translucent Backdrop
		const FVector2f BoxPosF(static_cast<float>(C.BoxPos.X), static_cast<float>(C.BoxPos.Y));
		const FVector2f BoxSizeF(static_cast<float>(C.BoxSize.X), static_cast<float>(C.BoxSize.Y));

		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 2,
			AllottedGeometry.ToPaintGeometry(BoxSizeF + FVector2f(2.f, 2.f), FSlateLayoutTransform(BoxPosF - FVector2f(1.f, 1.f))),
			WhiteBrush,
			ESlateDrawEffect::None,
			AccentColor.CopyWithNewOpacity((C.bFocused || C.bHasProblem) ? 0.95f : 0.65f)
		);

		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 3,
			AllottedGeometry.ToPaintGeometry(BoxSizeF, FSlateLayoutTransform(BoxPosF)),
			WhiteBrush,
			ESlateDrawEffect::None,
			C.bFocused ? QuickWatchCalloutStyle::BoxBgFocused : QuickWatchCalloutStyle::BoxBg
		);

		// Top 2px Accent Strip
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 4,
			AllottedGeometry.ToPaintGeometry(FVector2f(BoxSizeF.X, 2.f), FSlateLayoutTransform(BoxPosF)),
			WhiteBrush,
			ESlateDrawEffect::None,
			AccentColor
		);

		// 4. Actor Name Header
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId + 5,
			AllottedGeometry.ToPaintGeometry(FVector2f(BoxSizeF.X - 16.f, 16.f), FSlateLayoutTransform(BoxPosF + FVector2f(8.f, 5.f))),
			C.Header,
			HeaderFont,
			ESlateDrawEffect::None,
			C.bFocused ? QuickWatchCalloutStyle::AccentCyan : QuickWatchCalloutStyle::TextPrimary
		);

		// 5. Property / Value / Problem Lines
		float CurY = BoxPosF.Y + 23.f;
		for (const FCalloutLine& Line : C.Lines)
		{
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 5,
				AllottedGeometry.ToPaintGeometry(FVector2f(BoxSizeF.X - 16.f, 15.f), FSlateLayoutTransform(FVector2f(BoxPosF.X + 8.f, CurY))),
				Line.Text,
				BodyFont,
				ESlateDrawEffect::None,
				Line.Color
			);
			CurY += 15.f;
		}
	}

	int32 OutLayer = LayerId + 6;

	// Interactive Aim Picker HUD: Top Banner + Futuristic 4-Corner Reticle + Live Hover Info Card
	if (bDrawAimPick)
	{
		const FLinearColor AmberAccent(1.00f, 0.76f, 0.24f, 1.00f);
		const FLinearColor MutedText(0.70f, 0.75f, 0.85f, 0.95f);

		// 1. Top-center sleek Aim Picker status banner
		const FString BannerText = TEXT("AIM PICKER  •  [LMB / Enter] Select  •  [RMB / Esc] Cancel  •  [Shift] Include Player");
		const FVector2D BannerTextSize = FontMeasure->Measure(BannerText, HeaderFont);
		const FVector2f BannerSize(static_cast<float>(BannerTextSize.X + 28.0), 26.f);
		const FVector2f BannerPos(static_cast<float>((LocalSize.X - BannerSize.X) * 0.5), 14.f);

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer, AllottedGeometry.ToPaintGeometry(BannerSize + FVector2f(2.f, 2.f), FSlateLayoutTransform(BannerPos - FVector2f(1.f, 1.f))), WhiteBrush, ESlateDrawEffect::None, AmberAccent.CopyWithNewOpacity(0.9f));
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 1, AllottedGeometry.ToPaintGeometry(BannerSize, FSlateLayoutTransform(BannerPos)), WhiteBrush, ESlateDrawEffect::None, QuickWatchCalloutStyle::BoxBgFocused);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(BannerSize.X, 2.f), FSlateLayoutTransform(BannerPos)), WhiteBrush, ESlateDrawEffect::None, AmberAccent);
		FSlateDrawElement::MakeText(OutDrawElements, OutLayer + 3, AllottedGeometry.ToPaintGeometry(FVector2f(BannerSize.X - 16.f, 16.f), FSlateLayoutTransform(BannerPos + FVector2f(14.f, 6.f))), BannerText, HeaderFont, ESlateDrawEffect::None, AmberAccent);

		// 2. Futuristic 4-corner Reticle at active aim point (cursor or screen center)
		const FVector2D AimScreen = Sub->GetAimPickScreenPos();
		const FVector2f AimLocal(static_cast<float>(AimScreen.X * PixelToLocal.X), static_cast<float>(AimScreen.Y * PixelToLocal.Y));
		AActor* Hovered = Sub->GetAimPickHoveredActor();
		const bool bHasHit = Sub->HasAimPickHit() && IsValid(Hovered);
		const FLinearColor ReticleColor = bHasHit ? QuickWatchCalloutStyle::AccentCyan : MutedText;

		const float R = bHasHit ? 14.f : 11.f;
		const float CornerLen = 6.f;
		const float Thick = 2.f;

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(CornerLen, Thick), FSlateLayoutTransform(AimLocal + FVector2f(-R, -R))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(Thick, CornerLen), FSlateLayoutTransform(AimLocal + FVector2f(-R, -R))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(CornerLen, Thick), FSlateLayoutTransform(AimLocal + FVector2f(R - CornerLen, -R))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(Thick, CornerLen), FSlateLayoutTransform(AimLocal + FVector2f(R - Thick, -R))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(CornerLen, Thick), FSlateLayoutTransform(AimLocal + FVector2f(-R, R - Thick))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(Thick, CornerLen), FSlateLayoutTransform(AimLocal + FVector2f(-R, R - CornerLen))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(CornerLen, Thick), FSlateLayoutTransform(AimLocal + FVector2f(R - CornerLen, R - Thick))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(FVector2f(Thick, CornerLen), FSlateLayoutTransform(AimLocal + FVector2f(R - Thick, R - CornerLen))), WhiteBrush, ESlateDrawEffect::None, ReticleColor);

		// Center dot
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 3, AllottedGeometry.ToPaintGeometry(FVector2f(4.f, 4.f), FSlateLayoutTransform(AimLocal - FVector2f(2.f, 2.f))), WhiteBrush, ESlateDrawEffect::None, bHasHit ? AmberAccent : ReticleColor);

		// 3. Live Floating Hover Info Card beside reticle
		const FString Line1 = bHasHit ? Hovered->GetActorNameOrLabel() : TEXT("No actor under crosshair");
		const FString Line2 = bHasHit
			? FString::Printf(TEXT("%s  •  %.1f m"), *Hovered->GetClass()->GetName(), Sub->GetAimPickHitDistance() * 0.01f)
			: TEXT("Move cursor or aim camera over any actor");
		const FString Line3 = bHasHit
			? FString::Printf(TEXT("Component: %s"), *Sub->GetAimPickHoveredComponentName())
			: FString();

		double MaxCardW = FMath::Max(FontMeasure->Measure(Line1, HeaderFont).X, FontMeasure->Measure(Line2, BodyFont).X);
		if (!Line3.IsEmpty())
		{
			MaxCardW = FMath::Max(MaxCardW, FontMeasure->Measure(Line3, BodyFont).X);
		}
		const float CardW = static_cast<float>(FMath::Clamp(MaxCardW + 22.0, 180.0, 340.0));
		const float CardH = bHasHit ? 62.f : 44.f;

		float CardX = AimLocal.X + 22.f;
		float CardY = AimLocal.Y + 18.f;
		if (CardX + CardW > static_cast<float>(LocalSize.X) - 12.f)
		{
			CardX = AimLocal.X - CardW - 22.f;
		}
		if (CardY + CardH > static_cast<float>(LocalSize.Y) - 12.f)
		{
			CardY = AimLocal.Y - CardH - 18.f;
		}
		CardX = FMath::Clamp(CardX, 12.f, FMath::Max(12.f, static_cast<float>(LocalSize.X) - CardW - 12.f));
		CardY = FMath::Clamp(CardY, 48.f, FMath::Max(48.f, static_cast<float>(LocalSize.Y) - CardH - 12.f));

		const FVector2f CardPos(CardX, CardY);
		const FVector2f CardSize(CardW, CardH);
		const FLinearColor CardAccent = bHasHit ? QuickWatchCalloutStyle::AccentCyan : QuickWatchCalloutStyle::BoxBorder;

		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 2, AllottedGeometry.ToPaintGeometry(CardSize + FVector2f(2.f, 2.f), FSlateLayoutTransform(CardPos - FVector2f(1.f, 1.f))), WhiteBrush, ESlateDrawEffect::None, CardAccent.CopyWithNewOpacity(0.95f));
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 3, AllottedGeometry.ToPaintGeometry(CardSize, FSlateLayoutTransform(CardPos)), WhiteBrush, ESlateDrawEffect::None, QuickWatchCalloutStyle::BoxBgFocused);
		FSlateDrawElement::MakeBox(OutDrawElements, OutLayer + 4, AllottedGeometry.ToPaintGeometry(FVector2f(CardSize.X, 2.f), FSlateLayoutTransform(CardPos)), WhiteBrush, ESlateDrawEffect::None, CardAccent);

		FSlateDrawElement::MakeText(OutDrawElements, OutLayer + 5, AllottedGeometry.ToPaintGeometry(FVector2f(CardW - 16.f, 16.f), FSlateLayoutTransform(CardPos + FVector2f(9.f, 6.f))), Line1, HeaderFont, ESlateDrawEffect::None, bHasHit ? QuickWatchCalloutStyle::TextPrimary : MutedText);
		FSlateDrawElement::MakeText(OutDrawElements, OutLayer + 5, AllottedGeometry.ToPaintGeometry(FVector2f(CardW - 16.f, 15.f), FSlateLayoutTransform(CardPos + FVector2f(9.f, 24.f))), Line2, BodyFont, ESlateDrawEffect::None, bHasHit ? QuickWatchCalloutStyle::AccentCyan : MutedText);
		if (!Line3.IsEmpty())
		{
			FSlateDrawElement::MakeText(OutDrawElements, OutLayer + 5, AllottedGeometry.ToPaintGeometry(FVector2f(CardW - 16.f, 15.f), FSlateLayoutTransform(CardPos + FVector2f(9.f, 40.f))), Line3, BodyFont, ESlateDrawEffect::None, MutedText);
		}

		OutLayer += 6;
	}

	return OutLayer;
}

#endif