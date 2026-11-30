#pragma once

namespace GameServer
{
	class CCharacter;
	class CGameServer;

	class CWorldHubContents final : public ContentsRuntimeLib::IContents
	{
	public:
		static constexpr ContentsRuntimeLib::ContentsInstanceId kInstanceId = 1;

		explicit CWorldHubContents(CGameServer &server) noexcept;
		~CWorldHubContents() override;

		// 아래 플레이어 상태 조회와 변경은 허브 워커에서만 호출한다.
		void RegisterPlayer(PlayerId playerId);
		void OnPlayerDisconnected(PlayerId playerId);

		[[nodiscard]]	// 캐릭터가 이미 존재하는지 확인한다.
		bool HasCharacter(PlayerId playerId) const noexcept;
		[[nodiscard]]	// 로그인 성공 시 캐릭터 객체를 만들고 playerId에 캐릭터를 연결한다.
		bool AttachCharacter(PlayerId playerId, std::unique_ptr<CCharacter> upCharacter) noexcept;

	private:
		void OnUpdate() override;

	private:
		CGameServer &m_server;

		// 빈 값은 미로그인이다. 로그인 성공 캐릭터는 이 허브가 단독 소유한다.
		std::unordered_map<PlayerId, std::unique_ptr<CCharacter>> m_players;
	};
}