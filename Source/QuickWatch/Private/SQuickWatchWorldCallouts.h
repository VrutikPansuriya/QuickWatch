// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SLeafWidget.h"

class UQuickWatchSubsystem;
struct FSlateBrush;

#if !UE_BUILD_SHIPPING

class SQuickWatchWorldCallouts : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SQuickWatchWorldCallouts) {}
	SLATE_ARGUMENT(UQuickWatchSubsystem*, Subsystem)
SLATE_END_ARGS()

void Construct(const FArguments& InArgs);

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
		return FVector2D::ZeroVector;
	}

private:
	TWeakObjectPtr<UQuickWatchSubsystem> WeakSubsystem;
	FSlateFontInfo HeaderFont;
	FSlateFontInfo BodyFont;
	const FSlateBrush* WhiteBrush = nullptr;
};

#endif