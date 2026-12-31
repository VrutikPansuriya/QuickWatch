// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "QuickWatchTypes.h"

class AActor;
class UActorComponent;
class UFunction;

struct QUICKWATCH_API FQuickWatchPropertyNode
{
	FString Name;
	FString FullPath;
	FString TypeName;
	FString Category;
	FString FormattedValue;
	FQuickWatchTypedValue TypedValue;
	bool bCanExpand = false;
	bool bIsBool = false;
	bool bCanEdit = false;
	bool bIsNumeric = false;
	bool bIsReplicated = false;
	bool bIsFeatured = false;
	bool bIsContainer = false;
	bool bIsObjectRef = false;
	int32 ContainerCount = 0;
};

namespace QuickWatchReflection
{
	QUICKWATCH_API void ParsePathSegments(FName Path, TArray<FString>& OutSegments);

	QUICKWATCH_API FProperty* FindPropertyCaseInsensitive(const UStruct* Struct, const FString& Name);
	QUICKWATCH_API UFunction* FindZeroParamGetterFunction(const UClass* Cls, const FString& Name);
	QUICKWATCH_API bool IsSafeZeroParamGetter(const UFunction* Func);
	QUICKWATCH_API UActorComponent* FindComponentByQuery(AActor* Actor, const FString& Query);

	QUICKWATCH_API FString GetPropertyCategory(const FProperty* Prop);
	QUICKWATCH_API FString GetFunctionCategory(const UFunction* Func);
	QUICKWATCH_API bool IsQuickWatchFeatured(const FProperty* Prop);
	QUICKWATCH_API bool IsQuickWatchFeatured(const UFunction* Func);
	QUICKWATCH_API bool IsEngineBasePackage(const UClass* Cls);
	QUICKWATCH_API bool IsBlueprintProperty(const FProperty* Prop);
	QUICKWATCH_API bool ShouldSkipInternalProperty(const FProperty* Prop);
	QUICKWATCH_API FString GetFriendlyPropertyType(const FProperty* Prop);
	QUICKWATCH_API FString MakeShortDisplayLabel(const FString& FullPath);

	QUICKWATCH_API bool CanEditProperty(const FProperty* Prop);
	QUICKWATCH_API bool IsNumericProperty(const FProperty* Prop);
	QUICKWATCH_API bool IsExpandableProperty(const FProperty* Prop);
	QUICKWATCH_API bool TryExtractLeadingNumber(const FString& Text, double& OutNumber);

	QUICKWATCH_API bool ResolvePathContainer(
		UObject* RootTarget,
		TArrayView<const FString> Segments,
		UObject*& OutObject,
		const UStruct*& OutStruct,
		const void*& OutContainer
	);

	// Typed property reading & precision-aware formatting (avoids string-based change detection)
	QUICKWATCH_API bool ReadTypedProperty(
		const FProperty* Prop,
		const void* ValuePtr,
		UObject* OwnerObj,
		FQuickWatchTypedValue& OutValue,
		int32 Precision = 2
	);

	QUICKWATCH_API bool ReadTypedValueBySegments(
		UObject* Target,
		TArrayView<const FString> Segments,
		FQuickWatchTypedValue& OutValue,
		int32 Precision = 2
	);

	QUICKWATCH_API bool ReadTypedValue(
		UObject* Target,
		FName Path,
		FQuickWatchTypedValue& OutValue,
		int32 Precision = 2
	);

	QUICKWATCH_API FString FormatTypedValue(const FQuickWatchTypedValue& Value, int32 Precision = 2);

	// Zero-allocation read using pre-parsed path segments (hot path for HUD & 3D Callouts)
	QUICKWATCH_API FString ReadValueBySegments(UObject* Target, TArrayView<const FString> Segments, int32 Precision = 2);

	// Convenience wrapper for one-off reads (e.g. Inspector preview / edit box)
	QUICKWATCH_API FString ReadValue(UObject* Target, FName Path, int32 Precision = 2);

	// Live-edits a bool/float/double/int/int64/enum/string/name/vector/rotator property at a dot-path
	QUICKWATCH_API bool WriteValue(UObject* Target, FName Path, const FString& NewValueText, FString& OutError);
	QUICKWATCH_API bool ToggleBoolValue(UObject* Target, FName Path);

	// Executes a zero-param UFunction (for Auto-Discovered Actions / Function Browser)
	QUICKWATCH_API bool ExecuteZeroParamFunction(UObject* Target, UFunction* Func);

	// Lazy Property Tree Enumeration (supports structs, arrays, sets, maps, nested UObjects)
	QUICKWATCH_API void EnumerateObjectProperties(
		UObject* Target,
		const FString& BasePath,
		TArray<FQuickWatchPropertyNode>& OutNodes,
		bool bIncludeEngineProps = false,
		int32 Precision = 2
	);

	QUICKWATCH_API void ExpandPropertyPath(
		UObject* RootTarget,
		const FString& ParentPath,
		TArray<FQuickWatchPropertyNode>& OutChildren,
		bool bIncludeEngineProps = false,
		int32 Precision = 2,
		int32 MaxContainerElements = 64
	);

	// Recursive structured dump of any struct, UObject, TArray, TMap, or TSet up to MaxDepth
	QUICKWATCH_API FString DumpPropertyRecursive(
		UObject* RootTarget,
		const FString& PropertyPath,
		int32 MaxDepth = 4,
		int32 Precision = 2,
		int32 MaxElementsPerContainer = 32
	);

	// Full UFunction Introspection (Function Browser)
	QUICKWATCH_API FQuickWatchFunctionInfo DescribeFunction(UFunction* Func);
	QUICKWATCH_API void EnumerateClassFunctions(
		const UClass* Cls,
		TArray<FQuickWatchFunctionInfo>& OutFunctions,
		bool bIncludeEngineFunctions = false
	);

	// Object State Snapshot & Comparison
	QUICKWATCH_API FQuickWatchObjectSnapshot CaptureObjectSnapshot(
		UObject* Target,
		const FString& SnapshotName = TEXT(""),
		bool bIncludeEngineProps = false,
		int32 Precision = 2
	);

	QUICKWATCH_API FQuickWatchObjectDiffResult CompareSnapshots(
		const FQuickWatchObjectSnapshot& Left,
		const FQuickWatchObjectSnapshot& Right
	);

	QUICKWATCH_API FQuickWatchObjectDiffResult CompareObjects(
		UObject* LeftObj,
		UObject* RightObj,
		bool bIncludeEngineProps = false,
		int32 Precision = 2
	);
}
