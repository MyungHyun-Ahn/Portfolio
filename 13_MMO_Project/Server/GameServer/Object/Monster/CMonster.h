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
		// 바라보는 방향(길이 1)이다. 걸으면 걷는 방향, 스킬을 쓰면 조준한 방향으로 바뀐다. 클라이언트가 몸을 돌리는 규칙과 같다.
		[[nodiscard]]
		GameCoreLib::Geometry::SCoord2D GetFacing() const noexcept;

		// 아래 네 함수로 걷는다. 길의 꺾이는 점(모서리)마다 구간을 나눠, 한 구간씩 걸으며 주변 플레이어에게 이동 시작을 알린다.
		// 플레이어의 클라이언트가 길을 걷는 방식과 같다. 맵에 등록된 몬스터만 부른다.
		// - destination까지 길을 찾아 걷기 시작한다. 걷는 중이면 지금 자리에서 새 길로 바꾼다. 길이 없으면 아무것도 바꾸지 않고 false다.
		//   destination은 CNavMesh::ProjectPoint로 고른 점이어야 한다.
		[[nodiscard]]
		bool 		WalkTo(GameCoreLib::Geometry::SCoord2D destination);
		// - 지금 자리에 서고 남은 길도 버린다. 서 있으면 아무 일도 없다.
		void 		StopWalk() override;
		// - 이번 스텝에 모서리에 닿으면 다음 구간을 이어, 모서리에서 멈추지 않게 한다. CMonsterAI::UpdateState가 매 프레임 부른다.
		//   tickSeconds는 곧이어 OnUpdate에 넘길 값과 같아야 한다.
		void 		ContinueWalk(double tickSeconds);
		// - 이번 스텝에 길 끝에 닿는다. 서 있으면 false다.
		[[nodiscard]]
		bool 		IsArriving(double tickSeconds) const noexcept;

		// 걷는 중이면 한 스텝 움직이고, 섹터가 바뀌면 옮긴다. 도착하면 로그를 남기고 AI에 알린다. 맵에 등록된 몬스터만 부른다.
		void 		OnUpdate(double tickSeconds) noexcept override;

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
		// 승인되면 조준한 쪽을 바라보고 AI에 알린다. 응답을 보낼 플레이어가 없으므로 늘 true다.
		[[nodiscard]]
		bool 						OnSkillResult(GameData::EResultCode result, const Game::SReqSkill &request) override;

		[[nodiscard]]
		Game::SObjectDataUPtr 		MakeSpawnData() const override;

	private:
		// 공개 생성자가 표에서 찾은 행으로 부른다. 능력치를 CUnit에 넘기려면 행이 먼저 있어야 한다.
		CMonster(const GameData::Server::Monster::SMonsterRow &data, GameCoreLib::Geometry::SCoord2D position,
			Map::Spawner::CSpawner *pSpawner) noexcept;
		// 몬스터의 이동 속도는 Monster 표의 값이다. 클라이언트도 같은 값으로 움직인다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;
		// 이번 스텝에 지금 걷는 구간의 끝에 닿는다. 서 있으면 이미 닿아 있는 것으로 본다.
		[[nodiscard]]
		bool reachesSegmentEnd(double tickSeconds) const noexcept;
		// start를 거쳐 남은 길의 첫 점으로 출발하고 알린다. 그 점은 남은 길에서 뺀다. 남은 길이 있을 때만 부른다.
		void startNextSegment(GameCoreLib::Geometry::SCoord2D start);

	private:
		// Monster 표의 행이다. 몬스터 ID, 몸 반지름, 이동 속도는 여기서 읽는다. 능력치는 만들 때 CUnit에 옮겼으므로 여기서 읽지 않는다.
		// 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Monster::SMonsterRow *const 	m_pData;
		Map::Spawner::CSpawner *const							m_pSpawner;
		// 지금 걷는 구간 다음에 지날 점들이다. 마지막 구간을 걷고 있거나 서 있으면 비어 있다.
		PathPointVec 											m_remainingPath;
		// 막 나온 몬스터는 클라이언트에서도 +X 쪽을 본다.
		GameCoreLib::Geometry::SCoord2D 						m_facing{1.0, 0.0};
		CMonsterAI 												m_ai;
	};
}
