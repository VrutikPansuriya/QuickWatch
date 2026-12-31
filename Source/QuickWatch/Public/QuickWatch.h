// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

class QUICKWATCH_API FQuickWatchModule : public IModuleInterface
{
public:
	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

#if WITH_EDITOR
	static bool IsQuickWatchTabOpen();
	static void ToggleQuickWatchTab();
	static void OpenQuickWatchTab();
	static void CloseQuickWatchTab();
	static void AttachToSubsystem(class UQuickWatchSubsystem* Subsystem);
	static void DetachFromSubsystem(class UQuickWatchSubsystem* Subsystem);

private:
	void RegisterMenus();
	TSharedRef<class SDockTab> OnSpawnQuickWatchTab(const class FSpawnTabArgs& SpawnTabArgs);
#endif
};
