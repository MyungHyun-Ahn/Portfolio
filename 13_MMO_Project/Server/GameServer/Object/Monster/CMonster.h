#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterRow;
}

namespace GameServer::Object::Monster
{
	class CMonster final : public CUnit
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
		// 몸 반지름은 Monster 표의 값이다.
		[[nodiscard]]
		uint32 		GetBodyRadiusCm() const noexcept override;
		// 이 몬스터의 판단을 맡는다.
		[[nodiscard]]
		CMonsterAI 	&GetAI() noexcept;

		// 때린 객체를 AI에 알린다.
		void 		OnDamaged(const CUnit &attacker) override;
		// 스포너가 낸 몬스터면 리스폰을 예약한다. 맵에서 빼는 것(CMap::LeaveObject)은 부르는 쪽이 한다.
		// 같은 피해 처리(CSkillManager::ApplyHits) 안에서 빠지므로 맵에 있는 몬스터는 살아 있다.
		void 		OnDeath() override;

		[[nodiscard]]
		GameData::EObjectType 		GetEnemyType() const noexcept override;
		[[nodiscard]]
		std::optional<PlayerId> 	GetSelfPlayerId() const noexcept override;
		[[nodiscard]]
		uint32 						GetSkillRangeToleranceCm() const noexcept override;
		// 응답을 보낼 플레이어가 없으므로 늘 true다. 몬스터 AI를 붙이면 결과를 AI에 알린다.
		[[nodiscard]]
		bool 						OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request) override;

		[[nodiscard]]
		Game::SObjectDataUPtr 		MakeSpawnData() const override;

	private:
		// 공개 생성자가 표에서 찾은 행으로 부른다. 능력치를 CUnit에 넘기려면 행이 먼저 있어야 한다.
		CMonster(const GameData::Server::Monster::SMonsterRow &data, GameCoreLib::Geometry::SCoord2D position,
			Map::Spawner::CSpawner *pSpawner) noexcept;
		// 몬스터의 이동 속도는 Monster 표의 값이다. 클라이언트도 같은 값으로 움직인다. 아직 이동을 시작시키는 곳은 없다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// Monster 표의 행이다. 몬스터 ID, 몸 반지름, 이동 속도는 여기서 읽는다. 능력치는 만들 때 CUnit에 옮겼으므로 여기서 읽지 않는다.
		// 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Monster::SMonsterRow *const 	m_pData;
		Map::Spawner::CSpawner *const							m_pSpawner;
		CMonsterAI 												m_ai;
	};
}
