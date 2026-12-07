// Created by Stalker7274

using UnrealBuildTool;

public class CustomNavigationChaos : ModuleRules
{
	public CustomNavigationChaos(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
				"Core",
				"CoreUObject",
				"Engine",
				"CustomNavigationUnreal",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
				"PhysicsCore",
		});
	}
}
