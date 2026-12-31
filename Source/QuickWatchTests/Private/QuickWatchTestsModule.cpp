// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

#include "Modules/ModuleManager.h"

class FQuickWatchTestsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};

IMPLEMENT_MODULE(FQuickWatchTestsModule, QuickWatchTests)
