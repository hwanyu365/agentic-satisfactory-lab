using UnrealBuildTool;

public class FactoryLens : ModuleRules
{
	public FactoryLens(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"DummyHeaders",
			"FactoryGame",
			"SML"
		});
	}
}
