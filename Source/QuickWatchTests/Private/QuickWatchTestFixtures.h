// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "QuickWatchTestFixtures.generated.h"

UENUM()
enum class EQuickWatchTestState : uint8
{
	Idle,
	Moving,
	Combat,
	Dead
};

USTRUCT()
struct FQuickWatchTestNestedStruct
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Level = 5;

	UPROPERTY()
	FVector Offset = FVector(10.0, 20.0, 30.0);
};

UCLASS()
class UQuickWatchTestObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	bool bIsAlive = true;

	UPROPERTY()
	int32 Ammo = 30;

	UPROPERTY()
	int64 Score = 123456789LL;

	UPROPERTY()
	float Health = 100.0f;

	UPROPERTY()
	double Stamina = 85.5;

	UPROPERTY()
	FString PlayerTag = TEXT("Alpha");

	UPROPERTY()
	FVector Velocity = FVector(100.0, 0.0, 0.0);

	UPROPERTY()
	FRotator Facing = FRotator(0.0, 90.0, 0.0);

	UPROPERTY()
	FLinearColor Tint = FLinearColor(0.25f, 0.5f, 0.75f, 1.0f);

	UPROPERTY()
	EQuickWatchTestState State = EQuickWatchTestState::Idle;

	UPROPERTY()
	FQuickWatchTestNestedStruct Stats;

	UPROPERTY()
	TArray<int32> InventoryIds = { 101, 202, 303 };

	UPROPERTY()
	TSet<FName> ActiveBuffs;

	UPROPERTY()
	TMap<FString, int32> Counters;

	UPROPERTY()
	TObjectPtr<UObject> LinkedTarget = nullptr;

	UFUNCTION(BlueprintCallable, Category = "QuickWatchTest")
	void ResetHealth()
	{
		Health = 100.0f;
	}

	UFUNCTION(BlueprintPure, Category = "QuickWatchTest")
	float GetHealthPercent() const
	{
		return Health / 100.0f;
	}
};
