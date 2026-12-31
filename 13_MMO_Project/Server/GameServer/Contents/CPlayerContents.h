#pragma once

namespace GameServer::Contents
{
	// 플레이어를 소유하는 콘텐츠만 사용하는 게임 서버 공통 기반이다.
	// - Map 과 Hub 두 가지
	class CPlayerContents : public ContentsRuntimeLib::IContents
	{
	public:
		~CPlayerContents() override;

		// 플레이어 상태는 이 콘텐츠의 담당 워커에서만 다룬다.
		virtual void OnPlayerDisconnected(PlayerId playerId) = 0;
		// 다른 맵으로 옮길 수 있는가. 캐릭터가 있고, 살아 있고, 입장을 마쳤어야 한다.
		[[nodiscard]]
		bool CanMovePlayer(PlayerId playerId) const noexcept;
		// 입장을 마친 플레이어만 넘긴다. 부르는 쪽이 확인한다(맵 이동은 CanMovePlayer, 마을 부활은 죽어 있는지). true는 큐 접수 성공이다. 승인은 인수한 대상 워커에서 실행한다.
		[[nodiscard]]
		virtual bool MovePlayerTo(PlayerId playerId, Map::CMap &target, WorldMoveApproval &&approve);

	protected:
		CPlayerContents(ContentsRuntimeLib::ContentsInstanceId instanceId, CGameServer &server) noexcept;
		void OnUpdate(std::chrono::milliseconds frameInterval) override;

	protected:
		[[nodiscard]]
		virtual bool IsWorldMovePending(PlayerId playerId) const noexcept;

	protected:
		CGameServer &m_server;
		// 빈 캐릭터는 허브에 등록된 미로그인 플레이어다.
		PlayerUMap m_players;
	};
}
