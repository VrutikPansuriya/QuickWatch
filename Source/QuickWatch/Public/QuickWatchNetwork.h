// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/EngineTypes.h"
#include "QuickWatchTypes.h"

class AActor;
class UWorld;

struct QUICKWATCH_API FQuickWatchWorldInfo
{
	TWeakObjectPtr<UWorld> WeakWorld;
	FString WorldLabel; // e.g., "SERVER", "CLIENT 1", "STANDALONE", "EDITOR"
	FString WorldName;
	ENetMode NetMode = NM_Standalone;
	int32 PIEInstance = INDEX_NONE;
	int32 ActorCount = 0;
};

namespace QuickWatchNetwork
{
	QUICKWATCH_API FString NetModeToLabel(ENetMode NetMode, int32 PIEInstance = INDEX_NONE);
	QUICKWATCH_API FString NetRoleToString(ENetRole Role);

	// Enumerates all active PIE / Game worlds in the current Unreal Engine process
	QUICKWATCH_API void EnumerateGameWorlds(TArray<FQuickWatchWorldInfo>& OutWorlds);

	// Extracts network identity metadata for an actor
	QUICKWATCH_API FString GetActorOwnerConnectionName(const AActor* Actor);
	QUICKWATCH_API bool IsActorLocallyControlled(const AActor* Actor);

	// Compares replicated actors & their replicated properties across all active PIE worlds (Server + Clients)
	QUICKWATCH_API void BuildMultiplayerComparison(
		TArray<FQuickWatchNetActorSummary>& OutSummaries,
		const FString& ClassOrNameFilter = FString(),
		int32 Precision = 2
	);
}
