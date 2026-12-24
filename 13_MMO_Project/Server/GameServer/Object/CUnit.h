#pragma once

namespace GameServer::Object
{
	// 체력이 있고 스킬에 맞을 수 있는 객체(캐릭터, 몬스터)의 공통 부모다. 스킬의 대상은 이 타입으로만 다룬다.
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
		// 체력이 0이다. 죽은 객체는 트리거와 범위 판정에 걸리지 않는다.
		[[nodiscard]]
		bool 			IsDead() const noexcept;
		// 피해로 체력이 0이 되면 부른다. 죽었을 때 할 일은 종류마다 다르다.
		virtual void 	OnDeath() = 0;

	protected:
		CUnit(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position, uint32 hp, uint32 maxHp,
			uint32 attack, uint32 defense) noexcept;

	private:
		// - TODO: 추후 스텟 관리 클래스를 만들어 관리한다.
		uint32 			m_hp;
		uint32 			m_maxHp;
		uint32 			m_attack;
		uint32 			m_defense;
	};
}
