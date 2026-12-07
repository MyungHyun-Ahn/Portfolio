#pragma once

namespace GameServer
{
	class CMapManager final
	{
	public:
		CMapManager(ContentsRuntimeLib::CContentsRuntime &runtime, CGameServer &server,
			ContentsRuntimeLib::ContentsInstanceId firstInstanceId, uint32 sectorViewRadius) noexcept;

		// 반환된 맵에는 입장 자리 하나가 예약되어 있다. MovePlayerTo가 이 예약을 반드시 소비하거나 취소한다.
		[[nodiscard]]
		std::optional<std::reference_wrapper<CMap>> FindOrCreateMap(uint32 mapId,
			ContentsRuntimeLib::ContentsInstanceId requestedInstanceId, ContentsRuntimeLib::ContentsInstanceId sourceId);
		// 해당 인스턴스의 프레임 또는 완료에서만 사용한다. 다른 워커로 참조를 전달하지 않는다.
		[[nodiscard]]
		std::optional<std::reference_wrapper<CMap>> FindMapOnOwnerWorker(ContentsRuntimeLib::ContentsInstanceId instanceId) const;

		// 새 맵이 쓰는 섹터 조회 반경(서버 설정)이다. 생성 뒤 바뀌지 않아 어느 스레드에서 읽어도 된다.
		[[nodiscard]]
		uint32 GetSectorViewRadius() const noexcept;

		// 해당 맵의 담당 워커에서만 호출한다. 쓰기 락에서 유휴 여부를 다시 확인한 뒤 해제를 요청한다.
		void RequestRetireMap(CMap &map);
		// 허브 워커에서만 호출한다. 실행 목록에서 분리된 맵만 파괴한다.
		void ReapRetiredMaps();
		// 서버 종료 시 제어 스레드에서 호출한다. 이후 배정과 회수를 받지 않는다.
		void CloseWorldMoveQueues();
		// 지표 수집용. 맵 템플릿 ID별 (인원 합계, 인스턴스 최대 인원)을 채운다. 인원은 입장 예약·로딩 중인 자리를 포함한다.
		void CollectPlayerCounts(std::map<uint32, std::pair<uint64, uint32>> &outPlayersByMapId) const;

	private:
		ContentsRuntimeLib::CContentsRuntime 	&m_runtime;
		CGameServer 							&m_server;
		// 새로 만드는 모든 맵이 같은 조회 반경을 쓴다.
		const uint32 							m_sectorViewRadius;

		// 인스턴스 목록과 배정·회수 전환을 보호한다. 이 락을 쥔 채 아래 순서로만 더 잡는다.
		// - m_mapsRWLock → CMap의 이동 큐 락
		// - m_mapsRWLock → 런타임 등록 락 → 워커 작업 락 → 완료 메일박스 락
		// 런타임 락이나 이동 큐 락을 쥔 채 이 락을 잡지 않는다.
		mutable std::shared_mutex 				m_mapsRWLock;
		MapRefUMultiMap 																			m_mapsById;
		MapRefUMap 																					m_mapsByInstanceId;
		InstanceIdVec 																				m_retiringInstances;
		ContentsRuntimeLib::ContentsInstanceId 														m_nextInstanceId;

		bool m_isClosing = false;
	};
}
