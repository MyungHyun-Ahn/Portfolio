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
		// 이동과 시전, 이동 잠금을 끝낸다. 캐릭터는 쓰러진 채 맵에 남는다.
		// 놓아 둔 지속 범위와 날아가는 투사체도 남아 피해를 준다.
		void 	OnDeath() override;
		// 최대 체력으로 살아난다. 제자리에서 부활할 때와, 죽은 채로 마을에 들어올 때 부른다.
		void 	Revive();
		// 지금 맵의 스폰 좌표에서 살아난다. 부활할 마을이 지금 맵일 때 부른다. 본인에게는 부르는 쪽이 좌표를 알린다.
		void 	ReviveAtSpawn();
		// 죽은 뒤 부활 대기 시간(GlobalKey 7)이 지났는가. 마을에서 부활하려면 지나야 한다.
		[[nodiscard]]
		bool 	IsReviveDelayOver() const noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

		[[nodiscard]]
		GameData::EObjectType 		GetEnemyType() const noexcept override;
		[[nodiscard]]
		std::optional<PlayerId> 	GetSelfPlayerId() const noexcept override;
		// GameCheckKey 표의 값이다.
		[[nodiscard]]
		uint32 						GetSkillRangeToleranceCm() const noexcept override;
		// 요청한 플레이어에게 ResSkill을 보낸다. 승인이면 지금 서 있는 자리를 함께 보낸다.
		[[nodiscard]]
		bool 						OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request) override;

		// 아래 두 함수는 이 캐릭터의 플레이어가 보낸 이동 요청을 처리한다.
		// 요청자에게는 필요하면 NotiMoveSync를 먼저, 그다음 응답을 보낸다. 주변 플레이어에게도 통지한다. 이동 시작 목록은 요청자도 받고, 정지 통지는 요청자를 뺀다.
		// false면 호출부가 연결을 끊는다: 입장 대기 중에 온 요청이거나(잘못된 요청) 송신 큐에 접수되지 않았다.
		// - 길은 클라이언트가 찾고 서버는 요청한 구간이 막히지 않았는지만 본다. 막히지 않았으면 클라이언트가 보고한 자리를 거쳐 목적지로 간다.
		//   보고한 자리까지 갈 수 없으면 서버 좌표로 보정하고 거기서 바로 출발한다. 목적지까지 막혔거나 이동 잠금 중이면 보정하고 거절한다.
		//   죽어 있으면 보정하지 않고 거절한다.
		[[nodiscard]]
		bool HandleReqMoveStart(const Game::SReqMoveStart &request);
		// - 이동 중이면 목적지를 클라이언트가 멈춘 자리로 바꾼다. 거기까지 갈 수 없으면 현재 서버 좌표에 서고 보정한다.
		[[nodiscard]]
		bool HandleReqMoveStop(const Game::SReqMoveStop &request);

		// 지금은 CCharacter만 OnEnterMap과 OnLeaveMap을 구현하므로 가상 함수로 만들지 않았다.
		// 새 맵에 들어올 때 그 맵이 부른다. 죽어 있으면 살아난다.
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
		// 마지막으로 죽은 시각이다. 부활 대기 시간을 여기서부터 잰다.
		TimePoint 									m_diedAt{};
	};
}