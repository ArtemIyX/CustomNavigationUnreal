using UnrealBuildTool;

public class NavigationTests : ModuleRules
{
    public NavigationTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
        if (Target.Platform == UnrealTargetPlatform.Win64 && Target.Type == TargetType.Editor)
        {
            PrivateDependencyModuleNames.Add("LiveCoding");
        }

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
            }
        );

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "CoreUObject",
                "Engine",
                "Json",
                "Slate",
                "SlateCore", 
                "RecastThirdParty",
                "CustomNavigationUnreal"
            }
        );
    }
}