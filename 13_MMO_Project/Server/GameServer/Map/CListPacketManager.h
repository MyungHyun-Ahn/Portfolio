#pragma once

namespace GameServer::Map
{
	// 받는 사람이 같은 통지가 여러 개일 때, 같은 종류끼리 목록 패킷 하나로 모아 보낸다.
	// 받는 사람마다 하나씩만 가는 통지는 모을 것이 없으므로 단일 패킷(NotiSpawn, NotiDespawn)으로 보낸다.
	// - 섹터마다 하나씩 있다(CSector). 보내는 일은 자기 맵의 송신 함수로 한다.
	// - 생성·제거: 플레이어 한 명이 여러 객체를 받는다. 등록한 쪽이 Flush까지 하므로, 다음에 쓰는 쪽은 빈 목록에서 시작한다.
	//   둘 사이의 순서는 등록한 순서가 아니라 Flush에 적힌 순서다. 같은 객체의 생성과 제거를 이어서 등록하려면 그 사이에 Flush를 부른다.
	// - 이동 시작: 이 섹터를 보는 플레이어 모두가 같은 목록을 받는다. 플레이어 패킷을 처리하는 동안 모으고 CMap이 정한 때에 보낸다.
	//   받는 사람과 보내는 때가 생성·제거와 다르므로 FlushMoveStart를 따로 둔다.
	class CListPacketManager final
	{
	public:
		// map과 cell은 이 매니저를 가진 섹터의 맵과 위치다. 맵은 섹터보다 오래 산다.
		CListPacketManager(CMap &map, Sector::SSectorCell cell) noexcept
			: m_map(map)
			, m_cell(cell)
		{
		}

		// 목록에 더하고, 패킷 하나의 최대 개수가 차면 즉시 보낸다.
		void AddDespawn(NetEntityId netEntityId, PlayerId receiverId);
		void AddSpawn(Game::SObjectDataUPtr upObject, PlayerId receiverId);
		void AddMoveStart(const Game::SMoveStartData &moveStart);

		// 비어 있지 않은 목록만 제거, 생성 순서로 보내고 비운다.
		// 송신 실패는 알리지 않는다. 송신 큐가 가득 차면 네트워크 라이브러리가 그 연결을 끊고, 맵이 다음 프레임에 정리한다.
		// 직렬화 실패는 연결을 끊지 않고 그 목록만 버린다. 최대 개수를 가장 큰 객체로 정했으므로 정상 데이터에서는 생기지 않는다.
		void Flush(PlayerId receiverId);
		// 모인 이동 시작을 이 섹터를 보는 플레이어 모두에게 보내고 비운다. 받을 플레이어는 이때 모은다. 이동을 요청한 본인도 받는다.
		void FlushMoveStart();

	private:
		CMap 						&m_map;
		const Sector::SSectorCell 	m_cell;
		Game::SNotiDespawnList 		m_despawnList;
		Game::SNotiSpawnList 		m_spawnList;
		Game::SNotiMoveStartList 	m_moveStartList;
	};
}
