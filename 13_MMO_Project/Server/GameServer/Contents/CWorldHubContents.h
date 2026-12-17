#pragma once

namespace GameServer::Contents
{
	class CWorldHubContents final : public CPlayerContents
	{
	public:
		static constexpr ContentsRuntimeLib::ContentsInstanceId kInstanceId = 1;

		explicit CWorldHubContents(CGameServer &server) noexcept;
		~CWorldHubContents() override;

		// 아래 플레이어 상태 조회와 변경은 허브 워커에서만 호출한다.
		void RegisterPlayer(PlayerId playerId);
		void OnPlayerDisconnected(PlayerId playerId) override;

		// 캐릭터가 이미 존재하는지 확인한다.
		[[nodiscard]]
		bool HasCharacter(PlayerId playerId) const noexcept;
		// 로그인 성공 시 만든 캐릭터를 playerId에 연결한다. 허브 명단에 있고 캐릭터가 아직 없는 플레이어만 넘긴다.
		void AttachCharacter(PlayerId playerId, CCharacterPtr spCharacter) noexcept;
	};
}