using UnrealBuildTool;

public class FactoryArchitect : ModuleRules
{
	public FactoryArchitect(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"AbstractInstance",
			"DummyHeaders",
			"FactoryGame",
			"InputCore",
			"Slate",
			"SlateCore",
			"SML"
		});
	}
}
