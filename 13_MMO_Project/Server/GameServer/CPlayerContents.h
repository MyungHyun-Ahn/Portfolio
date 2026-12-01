#pragma once

namespace GameServer
{
	class CCharacter;
	class CGameServer;
	class CMap;

	// 플레이어를 소유하는 콘텐츠만 사용하는 게임 서버 공통 기반이다.
	// - Map 과 Hub 두 가지
	class CPlayerContents : public ContentsRuntimeLib::IContents
	{
	public:
		using PlayerUMap = std::unordered_map<PlayerId, std::unique_ptr<CCharacter>>;
		using WorldMoveApproval = std::function<bool(std::uint32_t, ContentsRuntimeLib::ContentsInstanceId)>;

		~CPlayerContents() override;

		// 플레이어 상태는 이 콘텐츠의 담당 워커에서만 다룬다.
		virtual void OnPlayerDisconnected(PlayerId playerId) = 0;
		[[nodiscard]]
		bool CanMovePlayer(PlayerId playerId) const noexcept;
		// true는 큐 접수 성공이다. 승인은 인수한 대상 워커에서 실행한다.
		[[nodiscard]]
		virtual bool MovePlayerTo(PlayerId playerId, CMap &target, WorldMoveApproval &&approve);

	protected:
		CPlayerContents(ContentsRuntimeLib::ContentsInstanceId instanceId, CGameServer &server) noexcept;
		void OnUpdate() override;

	protected:
		[[nodiscard]]
		virtual bool IsWorldMovePending(PlayerId playerId) const noexcept;

	protected:
		CGameServer &m_server;
		// 빈 캐릭터는 허브에 등록된 미로그인 플레이어다.
		PlayerUMap m_players;
	};
}
