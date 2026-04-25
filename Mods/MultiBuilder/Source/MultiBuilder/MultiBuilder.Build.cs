using UnrealBuildTool;

public class MultiBuilder : ModuleRules
{
	public MultiBuilder(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"InputCore",
				"FactoryGame",
				"SML"
			}
		);
	}
}

