// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "QuickWatchPresets.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace QuickWatchPresets
{
	FString GetPresetsFilePath()
	{
		return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("QuickWatch"), TEXT("Presets.json"));
	}

	static void ParseHudItemsArray(const TArray<TSharedPtr<FJsonValue>>& ItemsArray, TArray<FQuickWatchPresetItem>& OutItems)
	{
		for (const TSharedPtr<FJsonValue>& ItemVal : ItemsArray)
		{
			const TSharedPtr<FJsonObject>* ItemObj = nullptr;
			if (!ItemVal.IsValid() || !ItemVal->TryGetObject(ItemObj) || !ItemObj || !ItemObj->IsValid())
			{
				continue;
			}

			FQuickWatchPresetItem Item;
			(*ItemObj)->TryGetStringField(TEXT("TargetMode"), Item.TargetMode);
			(*ItemObj)->TryGetStringField(TEXT("ActorQuery"), Item.ActorQuery);
			(*ItemObj)->TryGetStringField(TEXT("PropertyPath"), Item.PropertyPath);
			(*ItemObj)->TryGetStringField(TEXT("Label"), Item.Label);
			(*ItemObj)->TryGetStringField(TEXT("Category"), Item.Category);

			if (!Item.PropertyPath.IsEmpty())
			{
				OutItems.Add(MoveTemp(Item));
			}
		}
	}

	static void ParseCalloutItemsArray(const TArray<TSharedPtr<FJsonValue>>& ItemsArray, TArray<FQuickWatchPresetCalloutItem>& OutItems)
	{
		for (const TSharedPtr<FJsonValue>& ItemVal : ItemsArray)
		{
			const TSharedPtr<FJsonObject>* ItemObj = nullptr;
			if (!ItemVal.IsValid() || !ItemVal->TryGetObject(ItemObj) || !ItemObj || !ItemObj->IsValid())
			{
				continue;
			}

			FQuickWatchPresetCalloutItem Item;
			(*ItemObj)->TryGetStringField(TEXT("TargetMode"), Item.TargetMode);
			(*ItemObj)->TryGetStringField(TEXT("TargetQuery"), Item.TargetQuery);
			(*ItemObj)->TryGetStringField(TEXT("PropertyPath"), Item.PropertyPath);
			(*ItemObj)->TryGetStringField(TEXT("Label"), Item.Label);

			if (!Item.PropertyPath.IsEmpty())
			{
				OutItems.Add(MoveTemp(Item));
			}
		}
	}

	bool LoadStore(FQuickWatchPresetStore& OutStore)
	{
		OutStore = FQuickWatchPresetStore();

		const FString FilePath = GetPresetsFilePath();
		FString JsonText;
		if (!FFileHelper::LoadFileToString(JsonText, *FilePath))
		{
			return false;
		}

		TSharedPtr<FJsonObject> RootObj;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
		if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
		{
			return false;
		}

		RootObj->TryGetStringField(TEXT("AutoLoadPreset"), OutStore.AutoLoadPreset);

		const TSharedPtr<FJsonObject>* PresetsObj = nullptr;
		if (RootObj->TryGetObjectField(TEXT("Presets"), PresetsObj) && PresetsObj && PresetsObj->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*PresetsObj)->Values)
			{
				if (!Pair.Value.IsValid())
				{
					continue;
				}

				FQuickWatchPresetData Data;

				// New format: { "HudItems": [...], "CalloutItems": [...] }
				const TSharedPtr<FJsonObject>* PresetObj = nullptr;
				if (Pair.Value->TryGetObject(PresetObj) && PresetObj && PresetObj->IsValid())
				{
					const TArray<TSharedPtr<FJsonValue>>* HudArray = nullptr;
					if ((*PresetObj)->TryGetArrayField(TEXT("HudItems"), HudArray) && HudArray)
					{
						ParseHudItemsArray(*HudArray, Data.HudItems);
					}

					const TArray<TSharedPtr<FJsonValue>>* CalloutArray = nullptr;
					if ((*PresetObj)->TryGetArrayField(TEXT("CalloutItems"), CalloutArray) && CalloutArray)
					{
						ParseCalloutItemsArray(*CalloutArray, Data.CalloutItems);
					}
				}
				else
				{
					// Backwards-compatible format: plain array of HUD items
					const TArray<TSharedPtr<FJsonValue>>* LegacyArray = nullptr;
					if (Pair.Value->TryGetArray(LegacyArray) && LegacyArray)
					{
						ParseHudItemsArray(*LegacyArray, Data.HudItems);
					}
				}

				if (Data.TotalCount() > 0)
				{
					OutStore.Presets.Add(Pair.Key, MoveTemp(Data));
				}
			}
		}

		return true;
	}

	bool SaveStore(const FQuickWatchPresetStore& InStore)
	{
		const FString FilePath = GetPresetsFilePath();
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);

		TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
		RootObj->SetStringField(TEXT("AutoLoadPreset"), InStore.AutoLoadPreset);

		TSharedRef<FJsonObject> PresetsObj = MakeShared<FJsonObject>();
		for (const TPair<FString, FQuickWatchPresetData>& Pair : InStore.Presets)
		{
			TSharedRef<FJsonObject> PresetObj = MakeShared<FJsonObject>();

			TArray<TSharedPtr<FJsonValue>> HudJsonItems;
			for (const FQuickWatchPresetItem& Item : Pair.Value.HudItems)
			{
				TSharedRef<FJsonObject> ItemObj = MakeShared<FJsonObject>();
				ItemObj->SetStringField(TEXT("TargetMode"), Item.TargetMode);
				ItemObj->SetStringField(TEXT("ActorQuery"), Item.ActorQuery);
				ItemObj->SetStringField(TEXT("PropertyPath"), Item.PropertyPath);
				ItemObj->SetStringField(TEXT("Label"), Item.Label);
				ItemObj->SetStringField(TEXT("Category"), Item.Category);
				HudJsonItems.Add(MakeShared<FJsonValueObject>(ItemObj));
			}
			PresetObj->SetArrayField(TEXT("HudItems"), HudJsonItems);

			TArray<TSharedPtr<FJsonValue>> CalloutJsonItems;
			for (const FQuickWatchPresetCalloutItem& Item : Pair.Value.CalloutItems)
			{
				TSharedRef<FJsonObject> ItemObj = MakeShared<FJsonObject>();
				ItemObj->SetStringField(TEXT("TargetMode"), Item.TargetMode);
				ItemObj->SetStringField(TEXT("TargetQuery"), Item.TargetQuery);
				ItemObj->SetStringField(TEXT("PropertyPath"), Item.PropertyPath);
				ItemObj->SetStringField(TEXT("Label"), Item.Label);
				CalloutJsonItems.Add(MakeShared<FJsonValueObject>(ItemObj));
			}
			PresetObj->SetArrayField(TEXT("CalloutItems"), CalloutJsonItems);

			PresetsObj->SetObjectField(Pair.Key, PresetObj);
		}
		RootObj->SetObjectField(TEXT("Presets"), PresetsObj);

		FString OutputString;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputString);
		if (!FJsonSerializer::Serialize(RootObj, Writer))
		{
			return false;
		}

		return FFileHelper::SaveStringToFile(OutputString, *FilePath);
	}
}