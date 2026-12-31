// Copyright (c) 2026 Vrutik Pansuriya. All Rights Reserved.

using UnrealBuildTool;

public class QuickWatchTests : ModuleRules
{
	public QuickWatchTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"QuickWatch"
			}
		);
	}
}
