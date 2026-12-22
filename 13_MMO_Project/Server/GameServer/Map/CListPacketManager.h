#pragma once

namespace GameServer::Map
{
	// 받는 사람이 같은 통지가 여러 개일 때, 같은 종류끼리 목록 패킷 하나로 모아 보낸다.
	// 받는 사람마다 하나씩만 가는 통지는 모을 것이 없으므로 단일 패킷(NotiSpawn, NotiDespawn)으로 보낸다.
	// - 섹터마다 하나씩 있다(CSector). 등록한 쪽이 Flush까지 하므로, 다음에 쓰는 쪽은 빈 목록에서 시작한다.
	// - 받을 플레이어는 부르는 쪽이 정하고, 보내는 일은 자기 맵의 송신 함수(CMap::SendToPlayer)로 한다.
	// - 종류 사이의 순서는 등록한 순서가 아니라 Flush에 적힌 순서다. 같은 객체의 생성과 제거를 이어서 등록하려면 그 사이에 Flush를 부른다.
	class CListPacketManager final
	{
	public:
		// map은 이 매니저를 가진 섹터의 맵이다. 섹터보다 오래 산다.
		explicit CListPacketManager(CMap &map) noexcept
			: m_map(map)
		{
		}

		// 목록에 더하고, 패킷 하나의 최대 개수가 차면 즉시 Flush한다.
		void AddDespawn(NetEntityId netEntityId, PlayerId receiverId);
		void AddSpawn(Game::SObjectDataUPtr upObject, PlayerId receiverId);

		// 비어 있지 않은 목록만 제거, 생성 순서로 보내고 비운다.
		// 송신 실패는 알리지 않는다. 송신 큐가 가득 차면 네트워크 라이브러리가 그 연결을 끊고, 단절 콜백이 정리한다.
		// 직렬화 실패는 연결을 끊지 않고 그 목록만 버린다. 최대 개수를 가장 큰 객체로 정했으므로 정상 데이터에서는 생기지 않는다.
		void Flush(PlayerId receiverId);

	private:
		CMap 					&m_map;
		Game::SNotiDespawnList 	m_despawnList;
		Game::SNotiSpawnList 	m_spawnList;
	};
}
