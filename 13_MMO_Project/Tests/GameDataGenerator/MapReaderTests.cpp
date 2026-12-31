#include "MHLib/MHLibPch.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "GameCoreLibPch.h"
#include "Server/GameDataAll.g.h"
#include "Client/GameDataAll.g.h"

namespace Server = GameData::Server;
namespace Client = GameData::Client;

// 저작 데이터에 없는 맵 번호다.
static constexpr std::uint32_t kAbsentMapId = 999;

// 정상 저작 파일은 두 대상 묶음의 실제 정적 조회로 확인한다.
static int CheckAuthored(const std::filesystem::path& data)
{
	auto server = Server::CGameDataTables::Load(data / "Server");
	auto client = Client::CGameDataTables::Load(data / "Client");
	if (!server || !client)
	{
		std::fprintf(stderr, "authored bundle: server=%d client=%d\n", !!server, !!client);
		return 1;
	}
	const auto* s = Server::World::CMapTable::Find(1);
	const auto* c = Client::World::CMapTable::Find(1);
	if (!s || !c || s->GetMapId() != 1 || c->GetMapId() != 1 || s->GetMapType() != GameData::MapType::Town ||
		s->GetMinXCm() != -5000 || s->GetMinYCm() != -5000 || s->GetMaxXCm() != 5000 || s->GetMaxYCm() != 5000 ||
		s->GetSpawnXCm() != 0 || s->GetSpawnYCm() != 0 || c->GetLevelAssetPath() != "/Game/Maps/Lvl_FlatTest")
	{
		return 2;
	}
	const auto* stats = Server::Player::CCharacterBaseStatsTable::FindDefault();
	if (!stats || stats->GetCharacterBaseStatsId() != 1 || stats->GetMaxHp() != 100 || stats->GetAttack() != 10 ||
		stats->GetDefense() != 5 || stats->GetMoveSpeedCmPerSecond() != 450 || stats->GetBodyRadiusCm() != 42 ||
		Server::Player::CCharacterBaseStatsTable::GetMaxBodyRadiusCm() != 42 ||
		Server::Player::CCharacterBaseStatsTable::Find(2))
	{
		return 3;
	}
	using Map = Server::World::CMapTable;
	const auto *pLayout = Map::FindSectorLayout(1);
	if (!pLayout || pLayout->m_columns != 5 || pLayout->m_rows != 5 || Map::FindSectorLayout(kAbsentMapId))
	{
		return 11;
	}
	{
		Map independent;
		if (!independent.Load(data / "Server/World/Map.sdat") || !independent.Init() || Map::FindSectorLayout(1) != pLayout)
		{
			return 12;
		}
	}
	// 저작 데이터의 모든 맵에 내비메시가 있고, 마을과 숲의 스폰 좌표는 그 위에 있다.
	for (const std::uint32_t mapId : {1u, 2u})
	{
		const auto *pServerNavMesh = Map::FindNavMesh(mapId);
		const auto *pClientNavMesh = Client::World::CMapTable::FindNavMesh(mapId);
		if (!pServerNavMesh || !pClientNavMesh || pServerNavMesh->Raycast({0, 0}, {0, 0}) || pClientNavMesh->Raycast({0, 0}, {0, 0}))
		{
			return 14;
		}
	}
	if (Map::FindNavMesh(kAbsentMapId) || Client::World::CMapTable::FindNavMesh(kAbsentMapId))
	{
		return 15;
	}
	if (Map::FindSectorLayout(1) != pLayout || Map::Find(kAbsentMapId) || Client::World::CMapTable::Find(kAbsentMapId))
	{
		return 8;
	}
	// 사냥터에서 죽으면 마을에서 부활한다. 부활 대기 시간은 서버와 클라이언트가 같은 값을 쓴다.
	using ClientKeys = Client::Global::CGlobalKeyTable;
	if (Map::Find(2)->GetRespawnMapId() != 1 || Server::Global::CGlobalKeyTable::GetReviveDelaySeconds() != 5 ||
		ClientKeys::GetReviveDelaySeconds() != 5 || ClientKeys::GetAutoReviveSeconds() != 15)
	{
		return 16;
	}
	server.reset();
	return Map::FindSectorLayout(1) == nullptr && Map::FindNavMesh(1) == nullptr ? 0 : 13;
}

template<class Map, class Player, class Bundle>
static int CheckCandidate(const std::filesystem::path& root, const char* file, bool valid)
{
	// 규칙이 틀린 후보도 파일로는 정상이다. 거절한 단계는 부르는 쪽이 로그로 확인한다.
	Map map;
	if (!map.Load(root / file))
	{
		return 4;
	}
	auto bundle = Bundle::Load(root);
	if constexpr (!std::is_void_v<Player>)
	{
		if ((Player::FindDefault() != nullptr) != valid || (Player::Find(1) != nullptr) != valid)
		{
			return 9;
		}
	}
	if (valid)
	{
		return bundle && Map::Find(1) && Map::Find(2) ? 0 : 5;
	}
	return !bundle && !Map::Find(1) && !Map::Find(2) ? 0 : 6;
}

int main(int argc, char** argv)
{
	if (argc == 2)
	{
		return CheckAuthored(argv[1]);
	}
	if (argc != 4)
	{
		return 7;
	}
	if (std::string_view(argv[2]) == "GlobalKey")
	{
		const auto expected = static_cast<std::uint32_t>(std::stoul(argv[3]));
		const auto bundle = Server::CGameDataTables::Load(argv[1]);
		// expected가 0이면 Validate()가 걸러 로드가 실패해야 한다. 값은 로드에 성공한 표에서만 읽는다.
		if (!bundle)
		{
			return expected == 0 ? 0 : 10;
		}
		return expected != 0 && Server::Global::CGlobalKeyTable::GetDefaultTownMapId() == expected ? 0 : 10;
	}
	const bool valid = std::string_view(argv[3]) == "valid";
	if (std::string_view(argv[2]) == "Server")
	{
		return CheckCandidate<Server::World::CMapTable, Server::Player::CCharacterBaseStatsTable, Server::CGameDataTables>(
			argv[1], "World/Map.sdat", valid);
	}
	return CheckCandidate<Client::World::CMapTable, void, Client::CGameDataTables>(
		argv[1], "World/Map.cdat", valid);
}
