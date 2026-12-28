// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

using UnrealBuildTool;

public class LightCamsTests : ModuleRules
{
	public LightCamsTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Unity off on purpose: every spec's `namespace F<File>Private` + `using namespace` collides once concatenated.
		bUseUnity = false;

		// Specs include their shared helpers as "Support/<Header>.h".
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Specs"));

		// An Editor module: the specs run in the editor only, so no game target compiles them or needs CQTest.
		// UnrealEd and IrisCore: the LightCams.Net specs play listen and dedicated servers through CQTest's PIE network
		// component, which replicates through Iris in its header templates.
		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry", "Core", "CoreUObject", "Engine", "EngineSettings", "GameplayTags", "Json", "LightCams", "CQTest", "UnrealEd", "IrisCore" });
	}
}
