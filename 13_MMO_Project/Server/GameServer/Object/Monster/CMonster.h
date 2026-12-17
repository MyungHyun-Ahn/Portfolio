#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterRow;
}

namespace GameServer::Object::Monster
{
	class CMonster final : public CObject
	{
	public:
		// monsterId는 Monster 표에 있는 값이어야 한다.
		// pSpawner는 이 몬스터를 낸 스포너다. 스포너가 낸 몬스터가 아니면(이후 스킬 소환 등) nullptr이다.
		// 스포너는 맵이 소유하고 맵이 끝날 때까지 주소가 바뀌지 않는다. 몬스터는 같은 맵 안에서만 산다.
		// 스포너가 생성한 몬스터는 죽으면 해당 스포너에 리스폰을 예약한다.
		// 몬스터 AI를 붙이면 스포너의 중심과 반경을 홈 영역으로 쓴다.
		CMonster(uint32 monsterId, GameCoreLib::Geometry::SCoord2D position, Map::Spawner::CSpawner *pSpawner) noexcept;
		~CMonster() override;

		[[nodiscard]]
		uint32 		GetMonsterId() const noexcept;
		[[nodiscard]]
		Map::Spawner::CSpawner	*GetSpawner() const noexcept;
		// 방어력과 몸 반지름은 Monster 표의 값이다.
		[[nodiscard]]
		uint32 		GetDefense() const noexcept;
		[[nodiscard]]
		uint32 		GetBodyRadiusCm() const noexcept override;

		// 피해를 받아 체력을 깎고 남은 체력을 반환한다. 0 아래로 내려가지 않는다. 통지는 부르는 쪽이 보낸다.
		uint32 		ApplyDamage(uint32 damage) noexcept;
		// 체력이 0이다.
		[[nodiscard]]
		bool 		IsDead() const noexcept;
		// 늘 걸린다. 체력이 0이 된 몬스터는 같은 피해 처리(CSkillManager::ApplyHits) 안에서 맵에서 빠지므로 맵에 있는 몬스터는 살아 있다.
		[[nodiscard]]
		bool 		CanBeDetected() const noexcept override;
		// 체력이 0이 되면 부른다. 스포너가 낸 몬스터면 리스폰을 예약한다. 맵에서 빼는 것(CMap::LeaveObject)은 부르는 쪽이 한다.
		void 		OnDeath();

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

	private:
		// 지금은 움직이지 않는다. 몬스터가 움직이게 되면 이동 속도를 Monster 표에 둔다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// Monster 표의 행이다. 변하지 않는 값(최대 체력, 방어력, 몸 반지름)은 여기서 읽는다.
		// 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Monster::SMonsterRow *const 	m_pData;
		Map::Spawner::CSpawner *const							m_pSpawner;

		// 변하는 값이다. 현재 체력은 표의 MaxHp로 시작한다.
		// - TODO: 추후 스텟 관리 클래스를 만들어 관리한다.
		uint32 				m_hp;
	};
}
