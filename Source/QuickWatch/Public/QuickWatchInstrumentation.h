// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
#include "UObject/WeakObjectPtr.h"

class UObject;
class UQuickWatchSubsystem;

#if !UE_BUILD_SHIPPING

/**
 * Selective, zero-global-hook RAII scope timer for monitoring specific C++ functions
 * in QuickWatch's Function Monitor & Timeline.
 */
class QUICKWATCH_API FQuickWatchScopedFunctionMonitor
{
public:
	FQuickWatchScopedFunctionMonitor(
		UObject* InTargetObject,
		const TCHAR* InClassName,
		const TCHAR* InFunctionName,
		const FString& InInputsSummary = FString()
	);

	~FQuickWatchScopedFunctionMonitor();

	void SetOutputs(const FString& InOutputsSummary, const FString& InReturnSummary = FString());

private:
	TWeakObjectPtr<UObject> TargetObject;
	FString ClassName;
	FString FunctionName;
	FString InputsSummary;
	FString OutputsSummary;
	FString ReturnSummary;
	double StartTimeSeconds = 0.0;
	bool bActive = false;
};

#endif // !UE_BUILD_SHIPPING

// ============================================================================
// Selective C++ Function, RPC & Timeline Event Instrumentation Macros
// Completely compiled out in Shipping builds.
// ============================================================================

#if !UE_BUILD_SHIPPING

	#define QUICK_WATCH_FUNC_OBJ(TargetObj, ClassNameLiteral, FuncNameLiteral) \
		FQuickWatchScopedFunctionMonitor _QWScopedFn_##__LINE__(TargetObj, TEXT(ClassNameLiteral), TEXT(FuncNameLiteral))

	#define QUICK_WATCH_FUNC_ARGS(TargetObj, ClassNameLiteral, FuncNameLiteral, InputsFmt, ...) \
		FQuickWatchScopedFunctionMonitor _QWScopedFn_##__LINE__(TargetObj, TEXT(ClassNameLiteral), TEXT(FuncNameLiteral), FString::Printf(TEXT(InputsFmt), ##__VA_ARGS__))

	#define QUICK_WATCH_FUNC(ClassNameLiteral, FuncNameLiteral) \
		QUICK_WATCH_FUNC_OBJ(this, ClassNameLiteral, FuncNameLiteral)

	#define QUICK_WATCH_RPC(TargetObj, RpcNameLiteral, DirectionLiteral, ParamsFmt, ...) \
		UQuickWatchSubsystem::RecordRpcEvent(TargetObj, TEXT(RpcNameLiteral), TEXT(DirectionLiteral), FString::Printf(TEXT(ParamsFmt), ##__VA_ARGS__))

	#define QUICK_WATCH_EVENT(WorldCtx, CategoryLiteral, MsgFmt, ...) \
		UQuickWatchSubsystem::RecordDeveloperEvent(WorldCtx, TEXT(CategoryLiteral), FString::Printf(TEXT(MsgFmt), ##__VA_ARGS__))

#else

	#define QUICK_WATCH_FUNC_OBJ(TargetObj, ClassNameLiteral, FuncNameLiteral) ((void)0)
	#define QUICK_WATCH_FUNC_ARGS(TargetObj, ClassNameLiteral, FuncNameLiteral, InputsFmt, ...) ((void)0)
	#define QUICK_WATCH_FUNC(ClassNameLiteral, FuncNameLiteral) ((void)0)
	#define QUICK_WATCH_RPC(TargetObj, RpcNameLiteral, DirectionLiteral, ParamsFmt, ...) ((void)0)
	#define QUICK_WATCH_EVENT(WorldCtx, CategoryLiteral, MsgFmt, ...) ((void)0)

#endif
