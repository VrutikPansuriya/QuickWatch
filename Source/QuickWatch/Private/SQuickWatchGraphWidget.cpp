// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "SQuickWatchGraphWidget.h"

#if !UE_BUILD_SHIPPING

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

void SQuickWatchGraphWidget::Construct(const FArguments& InArgs)
{
	TimeWindowSeconds = FMath::Max(1.0, InArgs._TimeWindowSeconds);
	LineColor = InArgs._LineColor;
	TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 9);
	LabelFont = FCoreStyle::GetDefaultFontStyle("Regular", 8);
	WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
}

void SQuickWatchGraphWidget::SetSeriesData(const FString& InTitle, const FQuickWatchNumericSeries& InSeries, int32 InPrecision)
{
	Title = InTitle;
	SeriesSnapshot = InSeries;
	Precision = FMath::Clamp(InPrecision, 0, 6);
}

void SQuickWatchGraphWidget::ClearData()
{
	Title.Reset();
	SeriesSnapshot.Reset();
}

int32 SQuickWatchGraphWidget::OnPaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	if (!WhiteBrush)
	{
		return LayerId;
	}

	const FVector2f Size(AllottedGeometry.GetLocalSize());
	if (Size.X < 20.f || Size.Y < 20.f)
	{
		return LayerId;
	}

	// Background
	FSlateDrawElement::MakeBox(
		OutDrawElements, LayerId,
		AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform()),
		WhiteBrush, ESlateDrawEffect::None,
		FLinearColor(0.05f, 0.06f, 0.09f, 0.96f)
	);

	constexpr float HeaderH = 22.f;
	constexpr float PadL = 10.f;
	constexpr float PadR = 10.f;
	constexpr float PadB = 8.f;
	const float PlotX = PadL;
	const float PlotY = HeaderH + 4.f;
	const float PlotW = FMath::Max(10.f, Size.X - PadL - PadR);
	const float PlotH = FMath::Max(10.f, Size.Y - PlotY - PadB);

	const FString HeaderText = SeriesSnapshot.Samples.Num() > 0
		? FString::Printf(TEXT("%s  |  Cur: %.*f   Min: %.*f   Max: %.*f   Avg: %.*f  (%ds)"),
			*Title,
			Precision, SeriesSnapshot.CurrentValue,
			Precision, SeriesSnapshot.Stats.MinValue,
			Precision, SeriesSnapshot.Stats.MaxValue,
			Precision, SeriesSnapshot.Stats.GetAverage(),
			FMath::RoundToInt(TimeWindowSeconds))
		: (Title.IsEmpty()
			? TEXT("Click [Graph] on any numeric pinned watch to plot live time-series data.")
			: FString::Printf(TEXT("%s (Waiting for numeric samples...)"), *Title));

	FSlateDrawElement::MakeText(
		OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(Size.X - 16.f, 16.f), FSlateLayoutTransform(FVector2f(8.f, 4.f))),
		HeaderText, TitleFont, ESlateDrawEffect::None,
		FLinearColor(0.88f, 0.92f, 0.98f, 1.f)
	);

	// Horizontal gridlines (top, mid, bottom)
	for (int32 G = 0; G < 3; ++G)
	{
		const float GY = PlotY + (PlotH * (static_cast<float>(G) / 2.f));
		TArray<FVector2f> GridPts = { FVector2f(PlotX, GY), FVector2f(PlotX + PlotW, GY) };
		FSlateDrawElement::MakeLines(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(),
			GridPts, ESlateDrawEffect::None,
			FLinearColor(0.20f, 0.25f, 0.35f, 0.45f), false, 1.f
		);
	}

	if (SeriesSnapshot.Samples.Num() < 2)
	{
		return LayerId + 2;
	}

	const double LatestTime = SeriesSnapshot.Samples.Last().Timestamp;
	const double MinTime = LatestTime - TimeWindowSeconds;

	double LocalMin = TNumericLimits<double>::Max();
	double LocalMax = TNumericLimits<double>::Lowest();
	int32 FirstVisibleIdx = 0;

	for (int32 Idx = 0; Idx < SeriesSnapshot.Samples.Num(); ++Idx)
	{
		if (SeriesSnapshot.Samples[Idx].Timestamp >= MinTime)
		{
			FirstVisibleIdx = Idx;
			break;
		}
	}

	for (int32 Idx = FirstVisibleIdx; Idx < SeriesSnapshot.Samples.Num(); ++Idx)
	{
		const double V = SeriesSnapshot.Samples[Idx].Value;
		LocalMin = FMath::Min(LocalMin, V);
		LocalMax = FMath::Max(LocalMax, V);
	}

	if (FMath::IsNearlyEqual(LocalMin, LocalMax, 1e-4))
	{
		LocalMin -= 1.0;
		LocalMax += 1.0;
	}
	const double ValueSpan = FMath::Max(1e-5, LocalMax - LocalMin);

	TArray<FVector2f> CurvePts;
	CurvePts.Reserve(SeriesSnapshot.Samples.Num() - FirstVisibleIdx);
	for (int32 Idx = FirstVisibleIdx; Idx < SeriesSnapshot.Samples.Num(); ++Idx)
	{
		const FQuickWatchNumericSample& S = SeriesSnapshot.Samples[Idx];
		const float AlphaX = static_cast<float>(FMath::Clamp((S.Timestamp - MinTime) / TimeWindowSeconds, 0.0, 1.0));
		const float AlphaY = static_cast<float>(FMath::Clamp((S.Value - LocalMin) / ValueSpan, 0.0, 1.0));
		CurvePts.Add(FVector2f(PlotX + AlphaX * PlotW, PlotY + (1.f - AlphaY) * PlotH));
	}

	if (CurvePts.Num() >= 2)
	{
		FSlateDrawElement::MakeLines(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(),
			CurvePts, ESlateDrawEffect::None,
			LineColor, true, 1.8f
		);
	}

	return LayerId + 3;
}

#endif
