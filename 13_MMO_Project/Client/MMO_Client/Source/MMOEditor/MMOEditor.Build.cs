using System.IO;
using UnrealBuildTool;

// 에디터에서만 쓰는 도구(배치와 내비메시 내보내기 등)를 둔다. 게임 빌드에는 들어가지 않는다.
public class MMOEditor : ModuleRules
{
	public MMOEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "MMO_Client",
			"NavigationSystem", "UnrealEd", "AssetTools", "Niagara", "NiagaraCore", "NiagaraShader", "NiagaraEditor" });
		// 경량(Stateless) 이미터 헤더는 엔진의 Internal 폴더에만 있어 프로젝트 모듈에는 경로가 잡히지 않는다(MMOSkillFxAssets).
		foreach (string Module in new[] { "Niagara", "NiagaraShader" })
		{
			PrivateIncludePaths.Add(Path.Combine(EngineDirectory, "Plugins/FX/Niagara/Source", Module, "Internal"));
		}
	}
}
