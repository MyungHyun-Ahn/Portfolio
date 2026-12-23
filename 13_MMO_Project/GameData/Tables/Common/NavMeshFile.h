#pragma once

// GameCoreLib(CNavMesh)와 MHLib(CLogger)를 먼저 포함한 곳에서 쓴다.
namespace GameData
{
	// <데이터 폴더>/NavMesh/<MapId>.navmesh를 읽는다. 읽지 못하면 로그를 남기고 false다.
	// 서버와 클라이언트의 CMapTable::Init()이 같이 쓴다.
	[[nodiscard]]
	inline bool LoadNavMesh(const std::filesystem::path& dataDirectory, std::uint32_t mapId, GameCoreLib::Navigation::CNavMesh& outNavMesh)
	{
		const auto path = dataDirectory / "NavMesh" / (std::to_string(mapId) + ".navmesh");
		if (outNavMesh.Load(path, mapId))
		{
			return true;
		}
		::MHLib::utils::CLogger::GetInstance()->WriteLog(::MHLib::utils::ELogLevel::Error, L"GameData", 0, std::source_location::current(),
			L"event=navmesh_load_failed map_id=%u path=%ls | 맵의 내비메시를 읽지 못했습니다.", mapId, path.c_str());
		return false;
	}
}
