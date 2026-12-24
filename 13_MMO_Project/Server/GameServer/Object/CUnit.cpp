#include "pch.h"
#include "Object/CObject.h"
#include "Object/CUnit.h"

namespace GameServer::Object
{
	CUnit::CUnit(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position, uint32 hp, uint32 maxHp,
		uint32 attack, uint32 defense) noexcept
		: CObject(objectType, position)
		, m_hp(hp)
		, m_maxHp(maxHp)
		, m_attack(attack)
		, m_defense(defense)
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

	bool CUnit::IsDead() const noexcept
	{
		return m_hp == 0;
	}
}
