#pragma once

// GameServer 수기 코드가 함께 쓰는 타입 이름을 한곳에 모은다. pch.h가 포함하므로 헤더와 .cpp 어디서나 쓸 수 있다.
// - 클래스를 추가하면 전방 선언과 Ptr·UPtr·WPtr 별칭을 여기에 추가한다.
// - 생성물(DB·패킷·게임 데이터)의 별칭은 각 생성 헤더에 그대로 둔다.
// - 표준 라이브러리와 ContentsRuntimeLib::ContentsInstanceId(IContents.h)가 먼저 들어와 있어야 한다.

// 정수
using int8 = std::int8_t;
using int16 = std::int16_t;
using int32 = std::int32_t;
using int64 = std::int64_t;
using uint8 = std::uint8_t;
using uint16 = std::uint16_t;
using uint32 = std::uint32_t;
using uint64 = std::uint64_t;

// 패킷 타입의 전방 선언. 헤더에서 이름만 쓸 때 패킷 헤더를 끌어오지 않도록 여기에 모은다.
namespace Game
{
	struct SCharacterData;
	struct SObjectData;
	struct SReqMoveStart;
	struct SReqMoveStop;
	struct SReqSkill;

	using SObjectDataPtr = std::shared_ptr<SObjectData>;
	using SObjectDataUPtr = std::unique_ptr<SObjectData>;
	using SObjectDataWPtr = std::weak_ptr<SObjectData>;
}

namespace GameServer
{
	// 식별자. 서로 섞어 쓰지 못하도록 별칭이 아닌 강타입으로 둔다.
	// - PlayerId: 플레이어 세션 등록부가 발급하는 런타임 식별자다. 네트워크 세션이나 영속 캐릭터 ID와 다른 타입이다.
	enum class PlayerId : uint64
	{
		Invalid = 0,
	};
	// - NetEntityId: 월드 객체 식별자다. 0은 발급하지 않는다. 접속 ID나 저장 캐릭터 ID와 다른 타입이다.
	enum class NetEntityId : uint64;
	// - SSectorCell: 맵 격자에서 섹터의 위치(열, 행)다.
	namespace Map::Sector
	{
		struct SSectorCell
		{
			uint32 m_x{};
			uint32 m_y{};
		};
	}

	// 서버 안에서 시간의 경과를 재는 시각이다. 벽시계와 달리 뒤로 가지 않는다.
	using TimePoint = std::chrono::steady_clock::time_point;

	// 전방 선언. 클래스는 자기 디렉터리의 하위 네임스페이스에 있다(Map/Sector → GameServer::Map::Sector).
	class CGameServer;
	namespace Config
	{
		struct SGameServerConfig;
	}
	namespace Contents
	{
		class CPlayerContents;
		class CWorldHubContents;
	}
	namespace Map
	{
		class CListPacketManager;
		class CMap;
		class CMapManager;
	}
	namespace Map::Sector
	{
		class CSector;
		class CSectorGrid;
	}
	namespace Map::Spawner
	{
		class CSpawner;
	}
	namespace Object
	{
		class CObject;
		class CUnit;
	}
	namespace Object::Character
	{
		class CCharacter;
	}
	namespace Object::Component
	{
		class CTriggerComponent;
		class ITriggerHandler;
	}
	namespace Object::Monster
	{
		class CMonster;
		class CMonsterAI;
	}
	namespace Object::SkillObject
	{
		class CAreaEffect;
		class CProjectile;
		class CSkillObject;
	}
	namespace Session
	{
		class CPlayerSessionRegistry;
		class CSequentialPlayerIdGenerator;
	}
	namespace Skill
	{
		class CSkillManager;
	}

	// 별칭은 어느 디렉터리에서나 한정자 없이 쓰도록 최상위 GameServer에 둔다.
	using CCharacterPtr = std::shared_ptr<Object::Character::CCharacter>;
	using CCharacterUPtr = std::unique_ptr<Object::Character::CCharacter>;
	using CCharacterWPtr = std::weak_ptr<Object::Character::CCharacter>;

	using CGameServerPtr = std::shared_ptr<CGameServer>;
	using CGameServerUPtr = std::unique_ptr<CGameServer>;
	using CGameServerWPtr = std::weak_ptr<CGameServer>;

	using CMapPtr = std::shared_ptr<Map::CMap>;
	using CMapUPtr = std::unique_ptr<Map::CMap>;
	using CMapWPtr = std::weak_ptr<Map::CMap>;

	using CMapManagerPtr = std::shared_ptr<Map::CMapManager>;
	using CMapManagerUPtr = std::unique_ptr<Map::CMapManager>;
	using CMapManagerWPtr = std::weak_ptr<Map::CMapManager>;

	using CSectorPtr = std::shared_ptr<Map::Sector::CSector>;
	using CSectorUPtr = std::unique_ptr<Map::Sector::CSector>;
	using CSectorWPtr = std::weak_ptr<Map::Sector::CSector>;

	using CSectorGridPtr = std::shared_ptr<Map::Sector::CSectorGrid>;
	using CSectorGridUPtr = std::unique_ptr<Map::Sector::CSectorGrid>;
	using CSectorGridWPtr = std::weak_ptr<Map::Sector::CSectorGrid>;

	using CObjectPtr = std::shared_ptr<Object::CObject>;
	using CObjectUPtr = std::unique_ptr<Object::CObject>;
	using CObjectWPtr = std::weak_ptr<Object::CObject>;

	using CPlayerContentsPtr = std::shared_ptr<Contents::CPlayerContents>;
	using CPlayerContentsUPtr = std::unique_ptr<Contents::CPlayerContents>;
	using CPlayerContentsWPtr = std::weak_ptr<Contents::CPlayerContents>;

	using CPlayerSessionRegistryPtr = std::shared_ptr<Session::CPlayerSessionRegistry>;
	using CPlayerSessionRegistryUPtr = std::unique_ptr<Session::CPlayerSessionRegistry>;
	using CPlayerSessionRegistryWPtr = std::weak_ptr<Session::CPlayerSessionRegistry>;

	using CSequentialPlayerIdGeneratorPtr = std::shared_ptr<Session::CSequentialPlayerIdGenerator>;
	using CSequentialPlayerIdGeneratorUPtr = std::unique_ptr<Session::CSequentialPlayerIdGenerator>;
	using CSequentialPlayerIdGeneratorWPtr = std::weak_ptr<Session::CSequentialPlayerIdGenerator>;

	using CSkillObjectPtr = std::shared_ptr<Object::SkillObject::CSkillObject>;
	using CSkillObjectUPtr = std::unique_ptr<Object::SkillObject::CSkillObject>;
	using CSkillObjectWPtr = std::weak_ptr<Object::SkillObject::CSkillObject>;

	using CWorldHubContentsPtr = std::shared_ptr<Contents::CWorldHubContents>;
	using CWorldHubContentsUPtr = std::unique_ptr<Contents::CWorldHubContents>;
	using CWorldHubContentsWPtr = std::weak_ptr<Contents::CWorldHubContents>;

	// 컨테이너와 콜백. 이름은 목적 + 컨테이너 종류(UMap·UMultiMap·USet·Vec·List·Deque·Queue)다.
	// - 대상 맵 ID와 인스턴스 ID를 받아 월드 이동을 승인한다.
	using WorldMoveApproval = std::function<bool(uint32, ContentsRuntimeLib::ContentsInstanceId)>;
	// - 대상 맵이 캐릭터를 넘겨받은 뒤, 요청한 세션에 성공 응답(세션 ID, 맵 ID, 인스턴스 ID)을 보낸다. 송신 큐에 접수되지 않으면 false다.
	using WorldMoveResponse = std::function<bool(uint64, uint32, ContentsRuntimeLib::ContentsInstanceId)>;
	// - 주변 조회가 조회 범위의 객체마다 부른다. 부르는 동안 섹터 명단을 고치지 않는다. false를 돌려주면 남은 객체를 돌지 않고 멈춘다.
	using ObjectVisitor = std::function<bool(const Object::CObject &)>;
	// - 활성 섹터의 객체마다 부른다. 갱신할 객체를 모을 때 쓰므로 고칠 수 있는 객체를 받는다. 부르는 동안에는 모으기만 한다.
	using ActiveObjectVisitor = std::function<void(Object::CObject &)>;
	// - 주변 조회가 조회 범위의 플레이어마다 부른다. 부르는 동안 섹터 명단을 고치지 않는다.
	using PlayerVisitor = std::function<void(PlayerId)>;
	// - 주변 조회가 조회 범위의 섹터마다 부른다. false를 돌려주면 남은 섹터를 돌지 않고 멈춘다.
	using SectorVisitor = std::function<bool(const Map::Sector::CSector &)>;
	using SectorObjectUMap = std::unordered_map<NetEntityId, CObjectPtr>;
	using SectorVec = std::vector<Map::Sector::CSector>;
	using EntityCellUMap = std::unordered_map<NetEntityId, Map::Sector::SSectorCell>;
	using PlayerUMap = std::unordered_map<PlayerId, CCharacterPtr>;
	using PlayerIdUSet = std::unordered_set<PlayerId>;
	// - 객체 ID 목록. 트리거의 겹침 목록처럼 순서가 의미 있을 때 쓴다.
	using NetEntityIdVec = std::vector<NetEntityId>;
	// - 같은 패킷을 받을 플레이어 목록.
	using PlayerIdVec = std::vector<PlayerId>;
	// - 플레이어 목록에서 찾아낸 세션 ID 목록. 네트워크 경계 안에서만 쓴다.
	using SessionIdVec = std::vector<uint64>;
	// - 입장 대기 중인 플레이어와 그 대기가 만료되는 시각.
	using PendingPlayerUMap = std::unordered_map<PlayerId, TimePoint>;
	using WorldMoveVec = std::vector<std::tuple<PlayerId, CCharacterPtr, WorldMoveApproval>>;
	// - 맵을 소유하지 않는 목록. 맵의 소유권은 런타임에 있다.
	using MapUMultiMap = std::unordered_multimap<uint32, Map::CMap *>;
	using MapUMap = std::unordered_map<ContentsRuntimeLib::ContentsInstanceId, Map::CMap *>;
	// - 한 프레임 동안만 쓰는 몬스터 목록. 몬스터의 소유권은 섹터에 있다. 프레임을 넘겨 갖고 있지 않는다.
	using MonsterVec = std::vector<Object::Monster::CMonster *>;
	// - 길을 차례로 지나는 점들이다. 꺾이는 점들과 마지막 목적지가 들어 있다(CNavMesh::FindPath).
	using PathPointVec = std::vector<GameCoreLib::Geometry::SCoord2D>;
	using SessionPlayerUMap = std::unordered_map<uint64, PlayerId>;
	using PlayerSessionUMap = std::unordered_map<PlayerId, uint64>;
	using PlayerOwnerUMap = std::unordered_map<PlayerId, ContentsRuntimeLib::ContentsInstanceId>;
}
