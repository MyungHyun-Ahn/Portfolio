#include "pch.h"
#include "Object/CObject.h"
#include "Skill/CSkillManager.h"
#include "Object/CUnit.h"
#include "Map/CListPacketManager.h"
#include "Map/Sector/CSector.h"
#include "Map/Sector/CSectorGrid.h"
#include "Contents/CPlayerContents.h"
#include "Map/CMap.h"

namespace GameServer::Object
{
	CUnit::CUnit(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position, uint32 hp, uint32 maxHp,
		uint32 attack, uint32 defense) noexcept
		: CObject(objectType, position)
		, m_hp(hp)
		, m_maxHp(maxHp)
		, m_attack(attack)
		, m_defense(defense)
		, m_skillManager(*this)
	{
	}

	uint32 CUnit::GetHp() const noexcept
	{
		return m_hp;
	}

	uint32 CUnit::GetMaxHp() const noexcept
	{
		return m_maxHp;
	}

	uint32 CUnit::GetAttack() const noexcept
	{
		return m_attack;
	}

	uint32 CUnit::GetDefense() const noexcept
	{
		return m_defense;
	}

	uint32 CUnit::ApplyDamage(uint32 damage) noexcept
	{
		m_hp -= (std::min)(m_hp, damage);
		return m_hp;
	}

	void CUnit::RestoreHp(uint32 amount)
	{
		const uint32 restoredHp = (std::min)(amount, m_maxHp - m_hp);
		if (restoredHp == 0)
		{
			return;
		}

		m_hp += restoredHp;

		// 다른 맵의 마을에서 부활할 때는 맵에 등록되기 전에 채운다.
		// - 보는 사람이 없으므로 알리지 않는다.
		if (GetMap() == nullptr)
		{
			return;
		}

		GetMap()->SendToPlayersInView(GetPosition(), Game::MakePacketNotiHpChange(static_cast<uint64>(GetNetEntityId()), m_hp));
	}

	bool CUnit::IsDead() const noexcept
	{
		return m_hp == 0;
	}

	void CUnit::OnDamaged(const CUnit &)
	{
	}

	Skill::CSkillManager &CUnit::GetSkillManager() noexcept
	{
		return m_skillManager;
	}

	void CUnit::StopWalk()
	{
		if (GetDestination())
		{
			StopMove();
			notifyMoveStop(GetSelfPlayerId());
		}
	}

	void CUnit::LockMove(TimePoint until)
	{
		// 잠금이 겹치면 늦게 끝나는 쪽을 남긴다. 긴 잠금 뒤에 짧은 잠금 스킬을 써도 앞의 잠금이 줄지 않는다. 클라이언트도 더 긴 잠금을 유지한다.
		m_moveLockedUntil = (std::max)(m_moveLockedUntil, until);
		StopWalk();
	}

	void CUnit::UnlockMove() noexcept
	{
		m_moveLockedUntil = {};
	}

	TimePoint CUnit::GetMoveLockedUntil() const noexcept
	{
		return m_moveLockedUntil;
	}
}
