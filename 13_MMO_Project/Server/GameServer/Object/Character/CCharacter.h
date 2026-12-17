#pragma once

namespace GameServer::Object::Character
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
		// 몸 반지름은 CharacterBaseStats 표의 값이다.
		[[nodiscard]]
		uint32 	GetBodyRadiusCm() const noexcept override;
		// 캐릭터는 늘 걸린다. 죽음이 생기고 죽은 채로 맵에 남게 되면 죽은 동안은 걸리지 않게 한다.
		[[nodiscard]]
		bool 	CanBeDetected() const noexcept override;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

		// 이 캐릭터의 스킬 상태와 스킬 요청 처리를 맡는다.
		[[nodiscard]]
		Skill::CSkillManager &GetSkillManager() noexcept;

		// 아래 두 함수는 이 캐릭터의 플레이어가 보낸 이동 요청을 처리한다.
		// 요청자에게는 필요하면 NotiMoveSync를 먼저, 그다음 응답을 보낸다. 주변 플레이어에게는 요청자를 빼고 통지한다.
		// false면 호출부가 연결을 끊는다: 입장 대기 중에 온 요청이거나(잘못된 요청) 송신 큐에 접수되지 않았다.
		// - 목적지를 맵 경계로 잘라 현재 서버 좌표에서 이동을 시작한다. 이동 잠금 중이면 서버 좌표(NotiMoveSync)와 거절 응답을 보낸다.
		[[nodiscard]]
		bool HandleReqMoveStart(const Game::SReqMoveStart &request);
		// - 이동 중이면 현재 서버 좌표에서 멈추고 주변에 알린다.
		[[nodiscard]]
		bool HandleReqMoveStop(const Game::SReqMoveStop &request);

		// 지금 자리에 세우고 until까지 이동 요청을 받지 않는다(스킬의 이동 잠금). 맵에 등록된 캐릭터만 부른다.
		// 이동 중이었으면 주변 플레이어에게 정지를 알린다. 본인은 뺀다. 본인은 잠근 쪽의 응답(ResSkill의 기준점)으로 멈춘 자리를 안다.
		void LockMove(TimePoint until);

		// 지금은 Enter, Leave 함수를 부르는 쪽이 Character 밖에 없으므로, 가상함수로 만들지 않았다.
		// 새 맵에 들어올 때 그 맵이 부른다.
		void OnEnterMap() noexcept;
		// 맵을 떠날 때(맵 이동, 연결 끊김) 그 맵이 부른다. 그 맵에서 하던 시전을 끊는다.
		// 맵 이동은 인계를 접수하기 전에 부르므로, 인계에 실패해 맵에 남아도 시전은 끊긴 상태다.
		void OnLeaveMap() noexcept;

	private:
		// 클라이언트가 보고한 좌표가 서버 좌표에서 허용치보다 멀면 요청자에게 서버 좌표를 보낸다(NotiMoveSync).
		// 보낼 필요가 없거나 송신 큐에 접수되면 true를 반환한다.
		[[nodiscard]]
		bool 		sendMoveSyncIfNeeded(int32 clientXCm, int32 clientYCm) const;
		// 요청자에게 서버 좌표를 보낸다(NotiMoveSync). 송신 큐에 접수되지 않으면 false다.
		[[nodiscard]]
		bool 		sendMoveSync() const;
		// 캐릭터의 이동 속도는 기록의 값이다.
		[[nodiscard]]
		double 		getMoveSpeedCmPerSecond() const noexcept override;

	private:
		const PlayerId 								m_playerId;
		Database::GameDB::Player::SDbCharacterUPtr 	m_upRecord;
		Skill::CSkillManager						m_skillManager;
		// 이 시각까지 이동 요청을 받지 않는다. 잠근 적이 없으면 처음 값(과거)이다.
		TimePoint 									m_moveLockedUntil{};
	};
}