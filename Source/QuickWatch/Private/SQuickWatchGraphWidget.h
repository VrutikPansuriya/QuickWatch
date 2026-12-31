// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Fonts/SlateFontInfo.h"
#include "QuickWatchTypes.h"
#include "Widgets/SLeafWidget.h"

struct FSlateBrush;

/**
 * Lightweight, zero-asset Slate real-time numeric graph widget for QuickWatch.
 * Renders a time-series curve with horizontal gridlines, min/max/avg labels, and current value badge.
 */
class SQuickWatchGraphWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SQuickWatchGraphWidget)
		: _TimeWindowSeconds(30.0)
		, _LineColor(FLinearColor(0.32f, 0.84f, 1.00f, 1.00f))
	{}
		SLATE_ARGUMENT(double, TimeWindowSeconds)
		SLATE_ARGUMENT(FLinearColor, LineColor)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetSeriesData(const FString& InTitle, const FQuickWatchNumericSeries& InSeries, int32 InPrecision = 2);
	void SetTimeWindowSeconds(double InSeconds) { TimeWindowSeconds = FMath::Max(1.0, InSeconds); }
	double GetTimeWindowSeconds() const { return TimeWindowSeconds; }
	void ClearData();

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled
	) const override;

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
	{
		return FVector2D(320.0, 125.0);
	}

private:
	FString Title;
	FQuickWatchNumericSeries SeriesSnapshot;
	double TimeWindowSeconds = 30.0;
	int32 Precision = 2;
	FLinearColor LineColor = FLinearColor(0.32f, 0.84f, 1.00f, 1.00f);
	FSlateFontInfo TitleFont;
	FSlateFontInfo LabelFont;
	const FSlateBrush* WhiteBrush = nullptr;
};

#endif
