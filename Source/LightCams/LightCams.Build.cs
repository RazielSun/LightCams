// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

using UnrealBuildTool;

public class LightCams : ModuleRules
{
	public LightCams(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Stages sit in their own folders; callers include their headers flat.
		PublicIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Public", "Stages"));
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Private", "Stages"));

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "GameplayTags" });

		// Plugin base directory for the Config/Tags search path.
		PrivateDependencyModuleNames.Add("Projects");
	}
}
