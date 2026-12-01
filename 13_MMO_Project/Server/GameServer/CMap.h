#pragma once

namespace GameServer
{
	class CGameServer;

	class CMap final : public CPlayerContents
	{
	public:
		CMap(ContentsRuntimeLib::ContentsInstanceId instanceId, std::uint32_t mapId, CGameServer &server) noexcept;

		// 접수에 실패하면 캐릭터와 승인 콜백을 가져가지 않는다.
		[[nodiscard]]
		bool QueueWorldMove(PlayerId playerId, std::unique_ptr<CCharacter> &&upCharacter, WorldMoveApproval &&approve);
		void CloseWorldMoveQueue();

		void OnPlayerDisconnected(PlayerId playerId) override;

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
		// 승인만 받은 플레이어는 수신하되 새 이동을 시작하지 않는다.
		std::unordered_set<PlayerId> m_pendingPlayers;

		// 월드 이동 관련
		std::mutex m_worldMoveQueueLock;
		WorldMoveQueue m_worldMoveQueue;
		bool m_isWorldMoveQueueClosed = false;
	};
}
