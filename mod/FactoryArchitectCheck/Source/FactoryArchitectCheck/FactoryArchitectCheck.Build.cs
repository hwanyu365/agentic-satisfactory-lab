using System.IO;
using UnrealBuildTool;

public class FactoryArchitectCheck : ModuleRules
{
	public FactoryArchitectCheck(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		// 배포용 모드는 시험만을 위한 함수를 내보내지 않는다 → 같은 소스를 함께 컴파일한다.
		PrivateIncludePaths.Add(Path.Combine(GetModuleDirectory("FactoryArchitect")));

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"AbstractInstance",
			"DummyHeaders",
			"FactoryGame",
			"InputCore",
			"SML"
		});
	}
}
