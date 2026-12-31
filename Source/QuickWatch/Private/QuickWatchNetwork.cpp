// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchNetwork.h"
#include "QuickWatchReflection.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

namespace QuickWatchNetwork
{
	FString NetModeToLabel(ENetMode NetMode, int32 PIEInstance)
	{
		switch (NetMode)
		{
		case NM_DedicatedServer:
			return TEXT("DEDICATED SERVER");
		case NM_ListenServer:
			return TEXT("LISTEN SERVER");
		case NM_Client:
			return PIEInstance >= 0
				? FString::Printf(TEXT("CLIENT %d"), PIEInstance)
				: TEXT("CLIENT");
		case NM_Standalone:
		default:
			return TEXT("STANDALONE");
		}
	}

	FString NetRoleToString(ENetRole Role)
	{
		switch (Role)
		{
		case ROLE_Authority: return TEXT("Authority");
		case ROLE_AutonomousProxy: return TEXT("AutonomousProxy");
		case ROLE_SimulatedProxy: return TEXT("SimulatedProxy");
		default: return TEXT("None");
		}
	}

	void EnumerateGameWorlds(TArray<FQuickWatchWorldInfo>& OutWorlds)
	{
		OutWorlds.Reset();
		if (!GEngine)
		{
			return;
		}

		int32 ClientCounter = 1;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!IsValid(World) || !World->IsGameWorld())
			{
				continue;
			}

			FQuickWatchWorldInfo Info;
			Info.WeakWorld = World;
			Info.WorldName = World->GetMapName();
			Info.NetMode = World->GetNetMode();
			Info.PIEInstance = Context.PIEInstance;
			if (Info.NetMode == NM_Client)
			{
				Info.WorldLabel = FString::Printf(TEXT("CLIENT %d"), ClientCounter++);
			}
			else
			{
				Info.WorldLabel = NetModeToLabel(Info.NetMode, Info.PIEInstance);
			}

			int32 Count = 0;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (IsValid(*It))
				{
					++Count;
				}
			}
			Info.ActorCount = Count;
			OutWorlds.Add(MoveTemp(Info));
		}

		// Sort servers first, then clients in order
		OutWorlds.Sort([](const FQuickWatchWorldInfo& A, const FQuickWatchWorldInfo& B)
		{
			const bool bAServer = (A.NetMode == NM_DedicatedServer || A.NetMode == NM_ListenServer);
			const bool bBServer = (B.NetMode == NM_DedicatedServer || B.NetMode == NM_ListenServer);
			if (bAServer != bBServer) return bAServer;
			return A.WorldLabel < B.WorldLabel;
		});
	}

	FString GetActorOwnerConnectionName(const AActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return TEXT("<None>");
		}
		if (UNetConnection* Conn = Actor->GetNetConnection())
		{
			return Conn->GetName();
		}
		if (AActor* Owner = Actor->GetOwner())
		{
			return Owner->GetActorNameOrLabel();
		}
		return TEXT("<None>");
	}

	bool IsActorLocallyControlled(const AActor* Actor)
	{
		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			return Pawn->IsLocallyControlled();
		}
		return false;
	}

	void BuildMultiplayerComparison(
		TArray<FQuickWatchNetActorSummary>& OutSummaries,
		const FString& ClassOrNameFilter,
		int32 Precision)
	{
		OutSummaries.Reset();

		TArray<FQuickWatchWorldInfo> Worlds;
		EnumerateGameWorlds(Worlds);
		if (Worlds.Num() == 0)
		{
			return;
		}

		// Group replicated actors across worlds by ClassName + ActorName
		struct FMatchedActorBucket
		{
			FString ClassName;
			FString MatchKey;
			TArray<TWeakObjectPtr<AActor>> PerWorldActors;
		};

		TMap<FString, FMatchedActorBucket> Buckets;

		for (int32 WorldIdx = 0; WorldIdx < Worlds.Num(); ++WorldIdx)
		{
			UWorld* World = Worlds[WorldIdx].WeakWorld.Get();
			if (!IsValid(World)) continue;

			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Actor = *It;
				if (!IsValid(Actor) || !Actor->GetIsReplicated())
				{
					continue;
				}

				const FString ClassName = Actor->GetClass()->GetName();
				const FString ActorName = Actor->GetName();
				if (!ClassOrNameFilter.IsEmpty() &&
				    !ClassName.Contains(ClassOrNameFilter, ESearchCase::IgnoreCase) &&
				    !ActorName.Contains(ClassOrNameFilter, ESearchCase::IgnoreCase))
				{
					continue;
				}

				const FString BucketKey = ClassName + TEXT("::") + ActorName;
				FMatchedActorBucket& Bucket = Buckets.FindOrAdd(BucketKey);
				if (Bucket.ClassName.IsEmpty())
				{
					Bucket.ClassName = ClassName;
					Bucket.MatchKey = ActorName;
					Bucket.PerWorldActors.SetNum(Worlds.Num());
				}
				Bucket.PerWorldActors[WorldIdx] = Actor;
			}
		}

		for (const TPair<FString, FMatchedActorBucket>& Pair : Buckets)
		{
			const FMatchedActorBucket& Bucket = Pair.Value;
			FQuickWatchNetActorSummary Summary;
			Summary.ActorClassName = Bucket.ClassName;
			Summary.ActorMatchKey = Bucket.MatchKey;

			UClass* SampleClass = nullptr;
			for (int32 WorldIdx = 0; WorldIdx < Worlds.Num(); ++WorldIdx)
			{
				AActor* Actor = Bucket.PerWorldActors[WorldIdx].Get();
				FQuickWatchNetInstanceValue Inst;
				Inst.WorldLabel = Worlds[WorldIdx].WorldLabel;
				if (IsValid(Actor))
				{
					if (!SampleClass) SampleClass = Actor->GetClass();
					Inst.bPresent = true;
					Inst.NetRole = NetRoleToString(Actor->GetLocalRole());
					Inst.bHasAuthority = Actor->HasAuthority();
					Inst.bIsLocallyControlled = IsActorLocallyControlled(Actor);
					Inst.OwnerConnection = GetActorOwnerConnectionName(Actor);
				}
				else
				{
					Inst.bPresent = false;
					Inst.NetRole = TEXT("Not Present");
					Inst.OwnerConnection = TEXT("<None>");
				}
				Summary.Instances.Add(MoveTemp(Inst));
			}

			if (!SampleClass)
			{
				continue;
			}

			// Collect replicated properties on this class
			for (TFieldIterator<FProperty> It(SampleClass); It; ++It)
			{
				const FProperty* Prop = *It;
				if (!Prop || !Prop->HasAnyPropertyFlags(CPF_Net))
				{
					continue;
				}

				FQuickWatchNetPropertyComparison PropComp;
				PropComp.PropertyName = Prop->GetName();
				PropComp.TypeName = QuickWatchReflection::GetFriendlyPropertyType(Prop);

				FQuickWatchTypedValue ReferenceTyped;
				bool bHasReference = false;

				for (int32 WorldIdx = 0; WorldIdx < Worlds.Num(); ++WorldIdx)
				{
					AActor* Actor = Bucket.PerWorldActors[WorldIdx].Get();
					FQuickWatchNetInstanceValue ValEntry = Summary.Instances[WorldIdx];
					if (IsValid(Actor))
					{
						const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(Actor);
						FQuickWatchTypedValue Typed;
						QuickWatchReflection::ReadTypedProperty(Prop, ValuePtr, Actor, Typed, Precision);
						ValEntry.Value = QuickWatchReflection::FormatTypedValue(Typed, Precision);

						if (!bHasReference)
						{
							ReferenceTyped = Typed;
							bHasReference = true;
						}
						else if (!ReferenceTyped.EqualsTyped(Typed))
						{
							PropComp.bHasMismatch = true;
						}
					}
					else
					{
						ValEntry.Value = TEXT("<Not Present>");
					}
					PropComp.InstanceValues.Add(MoveTemp(ValEntry));
				}

				if (PropComp.bHasMismatch)
				{
					++Summary.MismatchCount;
				}
				Summary.ReplicatedProperties.Add(MoveTemp(PropComp));
			}

			OutSummaries.Add(MoveTemp(Summary));
		}

		// Sort actors with mismatches first, then alphabetically
		OutSummaries.Sort([](const FQuickWatchNetActorSummary& A, const FQuickWatchNetActorSummary& B)
		{
			if (A.MismatchCount != B.MismatchCount) return A.MismatchCount > B.MismatchCount;
			return A.ActorMatchKey < B.ActorMatchKey;
		});
	}
}
