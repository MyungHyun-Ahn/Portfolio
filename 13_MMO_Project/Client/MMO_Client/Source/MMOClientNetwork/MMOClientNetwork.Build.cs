using System.IO;
using UnrealBuildTool;

public class MMOClientNetwork : ModuleRules
{
	public MMOClientNetwork(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "SlateCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine", "Slate", "UMG", "Niagara" });
		// 네이티브 라이브러리는 UE 전용 중간 경로에서 같은 컴파일러와 릴리스 CRT로 빌드한다.
		const string ToolVersion = "14.50.35717";
		if (Target.Platform != UnrealTargetPlatform.Win64 || Target.Architecture != UnrealArch.X64 ||
			Target.bUseStaticCRT ||
			(Target.Configuration == UnrealTargetConfiguration.Debug && Target.bDebugBuildsActuallyUseDebugCRT))
		{
			throw new BuildException("MMOClientNetwork requires Win64 x64 MSVC " + ToolVersion + " with release DLL CRT.");
		}
		string ProjectDir = Path.GetFullPath(Path.Combine(ModuleDirectory, "../.."));
		string Root = Path.GetFullPath(Path.Combine(ProjectDir, "../.."));
		PublicIncludePaths.Add(Path.Combine(Root, "GameData/Generated/Common"));
		PrivateIncludePaths.Add(Path.Combine(Root, "Client/ClientNetworkLib"));
		PrivateIncludePaths.Add(Path.Combine(Root, "Common/NetworkCommon"));
		PrivateIncludePaths.Add(Path.Combine(Root, "Client/GameClientLib"));
		PrivateIncludePaths.Add(Path.Combine(Root, "Common/GameCoreLib"));
		foreach (string Name in new[] { "GameClientLib", "GameCoreLib", "ClientNetworkLib", "NetworkCommonLib" })
		{
			PublicPreBuildLibraries.Add(Path.Combine(Root, "Build/Unreal/NativeNetwork", ToolVersion, Name, Name + ".lib"));
		}
		// Native table readers open loose files under ProjectContentDir, including in packaged builds.
		foreach (string Table in new[] { "Player/CharacterBaseStats.cdat", "World/Map.cdat", "ServerList/Server.cdat",
			"Monster/Monster.cdat", "Skill/Skill.cdat", "Effect/Effect.cdat", "Localization/String.cdat", "Global/GlobalKey.cdat" })
		{
			RuntimeDependencies.Add("$(ProjectDir)/Content/GameData/" + Table,
				Path.Combine(Root, "GameData/Generated/Data/Client", Table), StagedFileType.NonUFS);
		}
		foreach (string NavMeshPath in Directory.GetFiles(Path.Combine(Root, "GameData/NavMesh"), "*.navmesh"))
		{
			RuntimeDependencies.Add("$(ProjectDir)/Content/GameData/NavMesh/" + Path.GetFileName(NavMeshPath), NavMeshPath,
				StagedFileType.NonUFS);
		}
		foreach (string FileName in new[] { "NanumGothicBold.ttf", "K_Damage.ttf", "NOTICE.txt" })
		{
			RuntimeDependencies.Add("$(ProjectDir)/Content/Fonts/" + FileName, StagedFileType.NonUFS);
		}
		PublicSystemLibraries.Add("ws2_32.lib");
	}
}
