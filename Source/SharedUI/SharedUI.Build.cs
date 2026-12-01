// Copyright 2026 Nicolas Pauchet. All rights reserved.

using UnrealBuildTool;

public class SharedUI : ModuleRules
{
	public SharedUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
			{
				"ApplicationCore",
				"Core",
				"CoreUObject",
				"DeveloperSettings",
				"EnhancedInput",
				"Engine",
				"InputCore",
				"SlateCore",
				"UMG"
			});

		PrivateDependencyModuleNames.AddRange(new string[]
			{
				"Slate"
			});
	}
}
