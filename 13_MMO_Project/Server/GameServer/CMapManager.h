#pragma once

namespace GameServer
{
	class CGameServer;
	class CMap;

	class CMapManager final
	{
	public:
		CMapManager(ContentsRuntimeLib::CContentsRuntime &runtime, CGameServer &server,
			ContentsRuntimeLib::ContentsInstanceId firstInstanceId) noexcept;

		// 반환된 맵에는 입장 자리 하나가 예약되어 있다. MovePlayerTo가 이 예약을 반드시 소비하거나 취소한다.
		[[nodiscard]]
		std::optional<std::reference_wrapper<CMap>> FindOrCreateMap(std::uint32_t mapId,
			ContentsRuntimeLib::ContentsInstanceId requestedInstanceId, ContentsRuntimeLib::ContentsInstanceId sourceId);
		// 해당 인스턴스의 프레임 또는 완료에서만 사용한다. 다른 워커로 참조를 전달하지 않는다.
		[[nodiscard]]
		std::optional<std::reference_wrapper<CMap>> FindMapOnOwnerWorker(ContentsRuntimeLib::ContentsInstanceId instanceId) const;

		// 해당 맵의 담당 워커에서만 호출한다. 쓰기 락에서 유휴 여부를 다시 확인한 뒤 해제를 요청한다.
		void RequestRetireMap(CMap &map);
		// 허브 워커에서만 호출한다. 실행 목록에서 분리된 맵만 파괴한다.
		void ReapRetiredMaps();
		// 서버 종료 시 제어 스레드에서 호출한다. 이후 배정과 회수를 받지 않는다.
		void CloseWorldMoveQueues();

	private:
		ContentsRuntimeLib::CContentsRuntime 	&m_runtime;
		CGameServer 							&m_server;

		// 인스턴스 목록과 배정·회수 전환을 보호한다. 이 락을 쥔 채 아래 순서로만 더 잡는다.
		// - m_mapsRWLock → CMap의 이동 큐 락
		// - m_mapsRWLock → 런타임 등록 락 → 워커 작업 락 → 완료 메일박스 락
		// 런타임 락이나 이동 큐 락을 쥔 채 이 락을 잡지 않는다.
		mutable std::shared_mutex 				m_mapsRWLock;
		std::unordered_multimap<std::uint32_t, std::reference_wrapper<CMap>> 						m_mapsById;
		std::unordered_map<ContentsRuntimeLib::ContentsInstanceId, std::reference_wrapper<CMap>> 	m_mapsByInstanceId;
		std::vector<ContentsRuntimeLib::ContentsInstanceId> 										m_retiringInstances;
		ContentsRuntimeLib::ContentsInstanceId 														m_nextInstanceId;

		bool m_isClosing = false;
	};
}
