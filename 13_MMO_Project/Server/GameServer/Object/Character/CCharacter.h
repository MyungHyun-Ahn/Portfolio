#pragma once

namespace GameServer::Object::Character
{
	class CCharacter final : public CUnit
	{
	public:
		CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept;
		~CCharacter() override;

		[[nodiscard]]
		PlayerId GetPlayerId() const noexcept;
		[[nodiscard]]
		Game::SCharacterData GetCharacterData() const noexcept;
		// 불러온 기록이다. 체력, 공격력, 방어력은 만들 때 CUnit에 옮겼으므로 여기서 읽지 않는다.
		[[nodiscard]]
		const Database::GameDB::Player::SDbCharacter &GetRecord() const noexcept;
		// 몸 반지름은 CharacterBaseStats 표의 값이다.
		[[nodiscard]]
		uint32 	GetBodyRadiusCm() const noexcept override;
		// 아직 플레이어를 때리는 것이 없어 불리지 않는다. 몬스터가 공격하게 되면 시전과 이동을 끝내고 부활을 준비한다.
		void 	OnDeath() override;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

		// 이 캐릭터의 스킬 상태와 스킬 요청 처리를 맡는다.
		[[nodiscard]]
		Skill::CSkillManager &GetSkillManager() noexcept;

		// 아래 두 함수는 이 캐릭터의 플레이어가 보낸 이동 요청을 처리한다.
		// 요청자에게는 필요하면 NotiMoveSync를 먼저, 그다음 응답을 보낸다. 주변 플레이어에게도 통지한다. 이동 시작 목록은 요청자도 받고, 정지 통지는 요청자를 뺀다.
		// false면 호출부가 연결을 끊는다: 입장 대기 중에 온 요청이거나(잘못된 요청) 송신 큐에 접수되지 않았다.
		// - 길은 클라이언트가 찾고 서버는 요청한 구간이 막히지 않았는지만 본다. 막히지 않았으면 클라이언트가 보고한 자리를 거쳐 목적지로 간다.
		//   보고한 자리까지 갈 수 없으면 서버 좌표로 보정하고 거기서 바로 출발한다. 목적지까지 막혔거나 이동 잠금 중이면 보정하고 거절한다.
		[[nodiscard]]
		bool HandleReqMoveStart(const Game::SReqMoveStart &request);
		// - 이동 중이면 목적지를 클라이언트가 멈춘 자리로 바꾼다. 거기까지 갈 수 없으면 현재 서버 좌표에 서고 보정한다.
		[[nodiscard]]
		bool HandleReqMoveStop(const Game::SReqMoveStop &request);

		// 지금 자리에 세우고 until까지 이동 요청을 받지 않는다(스킬의 이동 잠금). 맵에 등록된 캐릭터만 부른다.
		// 이동 중이었으면 주변 플레이어에게 정지를 알린다. 본인은 뺀다. 본인은 잠근 쪽의 응답(ResSkill의 기준점)으로 멈춘 자리를 안다.
		void LockMove(TimePoint until);

		// 지금은 CCharacter만 OnEnterMap과 OnLeaveMap을 구현하므로 가상 함수로 만들지 않았다.
		// 새 맵에 들어올 때 그 맵이 부른다.
		void OnEnterMap() noexcept;
		// 맵을 떠날 때(맵 이동, 연결 끊김) 그 맵이 부른다. 그 맵에서 하던 시전을 끊는다.
		// 맵 이동은 인계를 접수하기 전에 부르므로, 인계에 실패해 맵에 남아도 시전은 끊긴 상태다.
		void OnLeaveMap() noexcept;

	private:
		// 클라이언트가 보고한 자리(client)를 믿을 수 있는지 본다. 걸어가는 길이 막히지 않았고 거리가 허용치(GameCheckKey 1) 안이면 true다.
		[[nodiscard]]
		bool 		canReach(GameCoreLib::Geometry::SCoord2D client) const;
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