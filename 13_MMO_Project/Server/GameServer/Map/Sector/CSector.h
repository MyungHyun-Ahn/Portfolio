#pragma once

namespace GameServer::Map::Sector
{
	class CSector
	{
	public:
		CSector(CMap &map, SSectorCell cell);
		CSector(const CSector &) = delete;
		CSector &operator=(const CSector &) = delete;
		CSector(CSector &&) = default;
		CSector &operator=(CSector &&) = delete;

		[[nodiscard]]
		bool 					EnterObject(const CObjectPtr &spObject);
		[[nodiscard]]
		bool 					LeaveObject(NetEntityId netEntityId);

		[[nodiscard]]
		const SectorObjectUMap 	&GetObjects() const noexcept;
		[[nodiscard]]
		const PlayerIdUSet 		&GetPlayerIds() const noexcept;

		// 이 섹터를 조회 범위에 둔 플레이어 수를 센다. 한 명이라도 있으면 활성이다.
		void 					AddViewer() noexcept;
		void 					RemoveViewer() noexcept;
		[[nodiscard]]
		bool 					IsActive() const noexcept;

		// 섹터는 목록을 갖고만 있다. 등록, 받는 사람, Flush 시점은 CMap이 정한다.
		[[nodiscard]]
		CListPacketManager 		&GetListPacketManager() noexcept;

	private:
		SectorObjectUMap 		m_objects;
		PlayerIdUSet 			m_playerIds;
		uint32 					m_viewerCount{0};
		CListPacketManager 		m_listPacketManager;
	};
}
