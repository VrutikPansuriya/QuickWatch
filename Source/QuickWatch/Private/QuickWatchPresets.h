// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "QuickWatchTypes.h"

namespace QuickWatchPresets
{
	FString GetPresetsFilePath();
	bool LoadStore(FQuickWatchPresetStore& OutStore);
	bool SaveStore(const FQuickWatchPresetStore& InStore);
}