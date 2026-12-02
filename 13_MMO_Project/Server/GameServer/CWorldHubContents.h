#pragma once

namespace GameServer
{
	class CCharacter;
	class CGameServer;
	class CMapManager;

	class CWorldHubContents final : public CPlayerContents
	{
	public:
		static constexpr ContentsRuntimeLib::ContentsInstanceId kInstanceId = 1;

		CWorldHubContents(CGameServer &server, CMapManager &mapManager) noexcept;
		~CWorldHubContents() override;

		// 아래 플레이어 상태 조회와 변경은 허브 워커에서만 호출한다.
		void RegisterPlayer(PlayerId playerId);
		void OnPlayerDisconnected(PlayerId playerId) override;

		// 캐릭터가 이미 존재하는지 확인한다.
		[[nodiscard]]
		bool HasCharacter(PlayerId playerId) const noexcept;
		// 로그인 성공 시 캐릭터 객체를 만들고 playerId에 캐릭터를 연결한다.
		[[nodiscard]]
		bool AttachCharacter(PlayerId playerId, std::unique_ptr<CCharacter> upCharacter) noexcept;

	private:
		void OnUpdate() override;

	private:
		CMapManager &m_mapManager;
	};
}