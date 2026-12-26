using System.IO;
using UnrealBuildTool;

public class FactoryArchitectPreview : ModuleRules
{
	public FactoryArchitectPreview(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PrivateIncludePaths.Add(Path.Combine(GetModuleDirectory("FactoryArchitect")));

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"FactoryArchitect",
			"FactoryGame",
			"ImageCore",
			"InputCore",
			"RenderCore",
			"RHI",
			"Slate",
			"SlateCore",
			"SlateRHIRenderer",
			"UMG"
		});
	}
}
