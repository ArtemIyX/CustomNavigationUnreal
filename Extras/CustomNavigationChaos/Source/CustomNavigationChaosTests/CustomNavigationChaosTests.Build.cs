// Created by Stalker7274

using UnrealBuildTool;

public class CustomNavigationChaosTests : ModuleRules
{
	public CustomNavigationChaosTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
				"Core",
				"CoreUObject",
				"Engine",
				"PhysicsCore",
				"CustomNavigationUnreal",
				"CustomNavigationChaos",
		});
	}
}
