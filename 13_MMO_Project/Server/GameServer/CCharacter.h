#pragma once

namespace GameServer
{
	class CCharacter final : public CObject
	{
	public:
		CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept;
		~CCharacter() override;

		[[nodiscard]]
		PlayerId GetPlayerId() const noexcept;
		[[nodiscard]]
		Game::SCharacterData GetCharacterData() const noexcept;
		[[nodiscard]]
		const Database::GameDB::Player::SDbCharacter &GetRecord() const noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

		// 이 캐릭터의 스킬 상태와 스킬 요청 처리를 맡는다.
		[[nodiscard]]
		CSkillManager &GetSkillManager() noexcept;

		// 아래 두 함수는 이 캐릭터의 플레이어가 보낸 이동 요청을 처리한다.
		// 요청자에게는 필요하면 NotiMoveSync를 먼저, 그다음 응답을 보낸다. 주변 플레이어에게는 요청자를 빼고 통지한다.
		// false면 호출부가 연결을 끊는다: 입장 대기 중에 온 요청이거나(잘못된 요청) 송신 큐에 접수되지 않았다.
		// - 목적지를 맵 경계로 잘라 현재 서버 좌표에서 이동을 시작한다.
		[[nodiscard]]
		bool HandleReqMoveStart(const Game::SReqMoveStart &request);
		// - 이동 중이면 현재 서버 좌표에서 멈추고 주변에 알린다.
		[[nodiscard]]
		bool HandleReqMoveStop(const Game::SReqMoveStop &request);

	private:
		// 클라이언트가 보고한 좌표가 서버 좌표에서 허용치보다 멀면 요청자에게 서버 좌표를 보낸다(NotiMoveSync).
		// 보낼 필요가 없거나 송신 큐에 접수되면 true를 반환한다.
		[[nodiscard]]
		bool 		sendMoveSyncIfNeeded(int32 clientXCm, int32 clientYCm) const;
		// 캐릭터의 이동 속도는 기록의 값이다.
		[[nodiscard]]
		double 		getMoveSpeedCmPerSecond() const noexcept override;

	private:
		const PlayerId 								m_playerId;
		Database::GameDB::Player::SDbCharacterUPtr 	m_upRecord;
		CSkillManager 								m_skillManager;
	};
}