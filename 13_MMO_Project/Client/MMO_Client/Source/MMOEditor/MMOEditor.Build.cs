using UnrealBuildTool;

// 에디터에서만 쓰는 도구(배치 내보내기 등)를 둔다. 게임 빌드에는 들어가지 않는다.
public class MMOEditor : ModuleRules
{
	public MMOEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "MMO_Client" });
	}
}
