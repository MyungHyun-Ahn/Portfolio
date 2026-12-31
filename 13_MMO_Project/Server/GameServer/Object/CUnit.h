#pragma once

namespace GameServer::Object
{
	// 체력이 있고 스킬을 쓰고 맞는 객체(캐릭터, 몬스터)의 공통 부모다. 스킬의 시전자와 대상은 이 타입으로만 다룬다.
	// 능력치는 종류와 상관없이 여기서 관리한다. 만들 때 캐릭터는 기록에서, 몬스터는 Monster 표에서 읽은 값을 받는다.
	// 객체를 소유한 콘텐츠의 워커에서만 쓴다.
	class CUnit : public CObject
	{
	public:
		[[nodiscard]]
		uint32 			GetHp() const noexcept;
		[[nodiscard]]
		uint32 			GetMaxHp() const noexcept;
		[[nodiscard]]
		uint32 			GetAttack() const noexcept;
		[[nodiscard]]
		uint32 			GetDefense() const noexcept;
		// 판정에서 이 객체를 이 반지름의 원으로 본다. 종류마다 읽는 곳이 다르다. (캐릭터는 CharacterBaseStats 표, 몬스터는 Monster 표)
		// 몸은 원으로 한정한다. 판정은 범위 모양 대 원(OverlapsCircle)뿐이다. 원이 아닌 몸(큰 보스, 벽)이 생기면
		// 반지름 대신 모양을 반환하게 바꾸고 모양 대 모양 판정을 더한다.
		// 새 종류를 더하면 그 종류의 가장 큰 몸 반지름도 GameData::Server::GetMaxBodyRadiusCm에 더한다.
		[[nodiscard]]
		virtual uint32 	GetBodyRadiusCm() const noexcept = 0;

		// 피해를 받아 체력을 깎고 남은 체력을 반환한다. 0 아래로 내려가지 않는다. 통지는 부르는 쪽이 보낸다.
		uint32 			ApplyDamage(uint32 damage) noexcept;
		// 체력을 amount만큼 채우고, 바뀐 체력을 이 객체를 보는 플레이어들에게 알린다(NotiHpChange. 플레이어면 본인도 받는다).
		// 최대 체력까지만 찬다. 이미 가득 차 있으면 알리지 않는다. 맵에 등록되기 전이면 보는 사람이 없으므로 채우기만 한다.
		void 			RestoreHp(uint32 amount);
		// 체력이 0이다. 죽은 객체는 트리거와 범위 판정에 걸리지 않는다.
		[[nodiscard]]
		bool 			IsDead() const noexcept;
		// 피해를 받고 살아 있으면 부른다. attacker는 때린 객체다. 맞았을 때 할 일이 있는 종류만 재정의한다.
		virtual void 	OnDamaged(const CUnit &attacker);
		// 피해로 체력이 0이 되면 부른다. 죽었을 때 할 일은 종류마다 다르다.
		virtual void 	OnDeath() = 0;

		// 이 객체의 스킬 상태와 스킬 사용을 맡는다.
		[[nodiscard]]
		Skill::CSkillManager &GetSkillManager() noexcept;

		// 이동 중이면 지금 자리에 서고 주변 플레이어에게 정지를 알린다. 서 있으면 아무 일도 없다. 맵에 등록된 객체만 부른다.
		// 플레이어 본인에게는 알리지 않는다. 멈춘 자리는 부르는 쪽이 따로 보낸다(NotiMoveSync나 ResSkill의 기준점).
		virtual void 	StopWalk();
		// 지금 자리에 세우고(StopWalk) until까지 움직이지 못하게 한다(스킬의 이동 잠금). 맵에 등록된 객체만 부른다.
		void 			LockMove(TimePoint until);
		void 			UnlockMove() noexcept;
		// 이동 잠금이 끝나는 시각이다. 잠근 적이 없으면 처음 값(과거)이다. 잠겼는지는 부르는 쪽이 판단한다.
		// 플레이어의 이동 요청은 도착 시각의 차이만큼 봐주고, 서버가 직접 움직이는 객체는 이 시각을 그대로 쓴다.
		[[nodiscard]]
		TimePoint 		GetMoveLockedUntil() const noexcept;

		// 아래 네 함수는 CSkillManager가 부른다. 스킬 처리에서 소유 객체의 종류마다 다른 부분이다.
		// - 스킬로 때릴 수 있는 객체 종류다. CUnit을 상속한 종류(캐릭터, 몬스터)여야 한다.
		[[nodiscard]]
		virtual GameData::EObjectType 		GetEnemyType() const noexcept = 0;
		// - 자기 행동을 알리는 통지에서 뺄 본인이다. 플레이어가 아니면 빈 값이다.
		[[nodiscard]]
		virtual std::optional<PlayerId> 	GetSelfPlayerId() const noexcept = 0;
		// - 사거리와 범위 판정의 허용 오차다. 클라이언트가 본 위치와 서버 좌표의 차이를 봐주는 값이라, 서버가 직접 움직이는 객체는 0이다.
		[[nodiscard]]
		virtual uint32 						GetSkillRangeToleranceCm() const noexcept = 0;
		// - 스킬을 승인했는지(Success) 거절했는지(그 밖의 값) 알린다. 승인은 이동을 잠근 뒤, 발동하기 전에 알린다.
		//   false면 호출부가 연결을 끊는다: 플레이어에게 보낼 응답이 송신 큐에 접수되지 않았다.
		[[nodiscard]]
		virtual bool 						OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request) = 0;

	protected:
		CUnit(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position, uint32 hp, uint32 maxHp,
			uint32 attack, uint32 defense) noexcept;

	private:
		// - TODO: 추후 스텟 관리 클래스를 만들어 관리한다.
		uint32 			m_hp;
		uint32 			m_maxHp;
		uint32 			m_attack;
		uint32 			m_defense;

		Skill::CSkillManager 	m_skillManager;
		// 이 시각까지 움직이지 못한다. 잠근 적이 없으면 처음 값(과거)이다.
		TimePoint 				m_moveLockedUntil{};
	};
}
