// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchInstrumentation.h"
#include "QuickWatchSubsystem.h"

#if !UE_BUILD_SHIPPING

FQuickWatchScopedFunctionMonitor::FQuickWatchScopedFunctionMonitor(
	UObject* InTargetObject,
	const TCHAR* InClassName,
	const TCHAR* InFunctionName,
	const FString& InInputsSummary)
	: TargetObject(InTargetObject)
	, ClassName(InClassName ? InClassName : TEXT(""))
	, FunctionName(InFunctionName ? InFunctionName : TEXT(""))
	, InputsSummary(InInputsSummary)
{
	if (!IsValid(InTargetObject) || FunctionName.IsEmpty())
	{
		return;
	}

	// Only pay timing overhead if this function is actively monitored or session is recording
	if (UQuickWatchSubsystem* Sub = UQuickWatchSubsystem::Get(InTargetObject))
	{
		if (Sub->IsFunctionMonitored(ClassName, FunctionName) || Sub->IsRecording())
		{
			StartTimeSeconds = FPlatformTime::Seconds();
			bActive = true;
		}
	}
}

void FQuickWatchScopedFunctionMonitor::SetOutputs(const FString& InOutputsSummary, const FString& InReturnSummary)
{
	OutputsSummary = InOutputsSummary;
	ReturnSummary = InReturnSummary;
}

FQuickWatchScopedFunctionMonitor::~FQuickWatchScopedFunctionMonitor()
{
	if (!bActive)
	{
		return;
	}

	const double DurationMs = (FPlatformTime::Seconds() - StartTimeSeconds) * 1000.0;
	UObject* Obj = TargetObject.Get();
	if (!IsValid(Obj))
	{
		return;
	}

	if (UQuickWatchSubsystem* Sub = UQuickWatchSubsystem::Get(Obj))
	{
		Sub->RecordFunctionCallInternal(Obj, ClassName, FunctionName, DurationMs, InputsSummary, OutputsSummary, ReturnSummary);
	}
}

#endif // !UE_BUILD_SHIPPING
