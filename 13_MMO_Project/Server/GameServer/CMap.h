#pragma once

namespace GameServer
{
	class CGameServer;
	class CMapManager;

	class CMap final : public CPlayerContents
	{
	public:
		CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, std::uint32_t mapId, std::uint32_t maxUserCount,
			std::chrono::seconds idleTimeout, CGameServer &server, CMapManager &mapManager) noexcept;
		~CMap() override;

		[[nodiscard]]
		std::uint32_t GetMapId() const noexcept;
		// 정원 미만이면 현재 점유 수를, 만석이면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<std::uint32_t> GetOccupancyIfNotFull() const noexcept;
		// 정원 미만일 때만 한 자리를 잡는다. 잡은 자리는 큐·인수·입주까지 이어지고 퇴장이나 취소에서 돌려준다.
		// CMapManager의 m_mapsRWLock을 쓰기로 잡은 곳에서만 호출한다. 회수 재검사와 새 예약이 같은 락에서 직렬화된다.
		[[nodiscard]]
		bool TryReserveWorldMoveLocked() noexcept;
		void CancelWorldMoveReservation() noexcept;
		// 담당 워커의 프레임에서만 호출한다.
		[[nodiscard]]
		bool IsIdle();

		// 성공하면 예약을 큐로 이어받는다. 실패하면 호출자가 예약을 취소한다.
		[[nodiscard]]
		bool QueueWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> &&upCharacter, WorldMoveApproval &&approve);
		void CloseWorldMoveQueue();

		void OnPlayerDisconnected(PlayerId playerId) override;
		[[nodiscard]]
		bool MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve) override;

	private:
		void OnUpdate() override;

		// 월드 이동 큐를 소비한다.
		void acceptWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> upCharacter, const WorldMoveApproval &approve);

	private:
		[[nodiscard]]
		bool IsWorldMovePending(PlayerId playerId) const noexcept override;

	private:
		using WorldMoveQueue = std::vector<std::tuple<PlayerId, std::unique_ptr<CCharacter>, WorldMoveApproval>>;

		const std::uint32_t m_mapId;
		const std::uint32_t m_maxUserCount;
		const std::chrono::seconds m_idleTimeout;
		CMapManager &m_mapManager;

		// 승인만 받은 플레이어는 수신하되 새 이동을 시작하지 않는다.
		std::unordered_set<PlayerId> m_pendingPlayers;

		// 월드 이동 큐와 닫힘 여부를 보호한다.
		std::mutex m_worldMoveQueueLock;
		WorldMoveQueue m_worldMoveQueue;
		bool m_isWorldMoveQueueClosed = false;

		// 예약부터 큐·인수 중 배치·로딩·입주까지 같은 한 자리로 센다.
		std::atomic<std::uint32_t> m_occupancy{0};
		// 담당 워커만 다룬다. 프레임에서 자리가 차 있던 마지막 시각이다.
		std::chrono::steady_clock::time_point m_emptySince;
	};
}
