#pragma once

namespace GameData::Server::Monster
{
	struct SMonsterRow;
}

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::Monster
{
	// 몬스터 한 마리의 판단을 맡는다. 누구를 쫓고 어떤 스킬을 쓸지 정한다. 몬스터(CMonster)가 하나씩 갖는다.
	// 언제 판단할지는 맵이 정한다. 판단할 시각이 된 몬스터를 골라 한 프레임에 정해진 수까지만 UpdateState()를 부른다(CMap::updateMonsterStates).
	// 몬스터가 있는 맵의 워커에서만 호출한다.
	class CMonsterAI final
	{
	public:
		// owner는 이 AI를 멤버로 가진 몬스터이고, data는 그 몬스터의 Monster 표 행이다.
		CMonsterAI(CMonster &owner, const GameData::Server::Monster::SMonsterRow &data);

		// 몬스터가 하나씩 갖는 상태다. 복사하면 한 몬스터의 상태가 두 벌이 되므로 막는다.
		CMonsterAI(const CMonsterAI &) = delete;
		CMonsterAI &operator=(const CMonsterAI &) = delete;
		CMonsterAI(CMonsterAI &&) = delete;
		CMonsterAI &operator=(CMonsterAI &&) = delete;

		// 다음에 판단할 시각이다. 이 시각이 지났어도 맵이 차례를 줄 때까지 기다린다.
		[[nodiscard]]
		TimePoint 	GetNextActionAt() const noexcept;
		// 지금 상태에서 할 일을 한 번 정하고, 다음 판단 시각을 행동 간격(GlobalKey 3) 뒤로 잡는다.
		void 		UpdateState();
		// 몬스터가 맞고 살아 있을 때 부른다. 쫓는 사람이 없을 때만 때린 사람을 쫓는다. 쫓는 중에는 대상을 바꾸지 않는다.
		// 맞았을 때 누구를 쫓을지는 이 함수에서만 정한다.
		void 		OnDamaged(const CUnit &attacker);

	private:
		// 몬스터가 지금 하는 일이다.
		enum class EMonsterState
		{
			Idle,		// 대기: 인식 범위에 들어온 플레이어를 찾는다
			Chase		// 추적: 대상에게 스킬을 쓸 자리까지 간다
		};

		void 		updateIdle();
		void 		updateChase();

		// 상태는 아래 두 함수로만 바꾼다. 추적을 시작할 때는 대상과 쓸 스킬을 항상 함께 정한다.
		void 		startIdle();
		// - 바로 움직일 수 있게 다음 판단 시각을 지금으로 당긴다.
		void 		startChase(NetEntityId targetId);

		// 쫓는 대상이다. 이 맵에 없거나(나갔거나 연결이 끊김) 죽었으면 nullptr이다.
		[[nodiscard]]
		const CUnit 				*findTarget() const;
		// 인식 범위(Monster 표의 DetectRangeCm)에 몸이 걸친 플레이어 중 가장 가까운 플레이어다. 죽은 플레이어는 뺀다.
		[[nodiscard]]
		std::optional<NetEntityId> 	findNearestPlayer() const;
		// 이 몬스터의 스킬(MonsterSkill 표) 중 하나를 비중(Weight)에 따라 뽑는다.
		[[nodiscard]]
		const GameData::Server::Skill::SSkillRow 	*pickSkill() const;

	private:
		CMonster 											&m_owner;
		const GameData::Server::Monster::SMonsterRow 		&m_data;
		EMonsterState 										m_state = EMonsterState::Idle;
		TimePoint 											m_nextActionAt;

		// 아래 둘은 추적 중일 때만 쓴다.
		// - 대상은 다음 프레임에 맵에서 사라질 수 있으므로 포인터가 아니라 ID로 기억한다.
		NetEntityId 										m_targetId{};
		// - 대상에게 쓰려고 미리 뽑아 둔 스킬이다. 이 스킬이 닿는 거리까지 다가간다.
		const GameData::Server::Skill::SSkillRow 			*m_pSkill{};
	};
}
