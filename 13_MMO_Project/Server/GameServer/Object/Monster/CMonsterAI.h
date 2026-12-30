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
	// 할 일을 둘로 나눈다.
	// - 가벼운 확인은 매 프레임 한다: 대상이 살아 있는지, 스킬이 닿는지, 멈출 거리에 들어왔는지.
	// - 무거운 일은 "행동"이라 부르고 한 프레임에 정해진 수까지만 한다: 주변 플레이어 찾기, 길 찾기, 스킬 사용.
	// 어디로 갈지는 여기서 정하고, 걷는 것은 몬스터(CMonster::WalkTo)가 한다.
	// 몬스터가 있는 맵의 워커에서만 호출한다.
	class CMonsterAI final
	{
	public:
		// owner는 이 AI를 멤버로 가진 몬스터이고, data는 그 몬스터의 Monster 표 행이다.
		// 만들 때 owner가 있는 자리가 스폰된 자리다. 추적을 그만두면 이 자리로 돌아온다.
		CMonsterAI(CMonster &owner, const GameData::Server::Monster::SMonsterRow &data);

		// 몬스터가 하나씩 갖는 상태다. 복사하면 한 몬스터의 상태가 두 벌이 되므로 막는다.
		CMonsterAI(const CMonsterAI &) = delete;
		CMonsterAI &operator=(const CMonsterAI &) = delete;
		CMonsterAI(CMonsterAI &&) = delete;
		CMonsterAI &operator=(CMonsterAI &&) = delete;

		// 다음 행동을 할 수 있는 시각이다. 맵은 이 시각이 이른 몬스터, 곧 오래 기다린 몬스터부터 갱신한다.
		[[nodiscard]]
		TimePoint 	GetNextActionAt() const noexcept;
		// 지금 상태에서 할 일을 하고, 걷는 중이면 길의 다음 구간을 잇는다. 활성 섹터의 몬스터마다 매 프레임 부른다.
		// 이동 시작을 알리므로 맵이 모인 이동 시작을 보내기 전에 부른다.
		// - tickSeconds: 이번 프레임에 몬스터가 걸을 시간이다.
		// - remainingActionCount: 이 프레임에 맵 전체에서 더 할 수 있는 행동 수다. 행동을 하면 하나 줄인다. 0이면 가벼운 확인만 한다.
		void 		UpdateState(double tickSeconds, uint32 &remainingActionCount);
		// 몬스터가 맞고 살아 있을 때 부른다. 쫓는 사람이 없을 때(대기, 귀환)만 때린 사람을 쫓는다. 쫓거나 공격하는 중에는 대상을 바꾸지 않는다.
		// 맞았을 때 누구를 쫓을지는 이 함수에서만 정한다.
		void 		OnDamaged(const CUnit &attacker);
		// 몬스터가 길을 끝까지 걸어 선 프레임에 부른다. 돌아가던 중이면 바로 대기로 바꾼다.
		// 다음 UpdateState()까지 미루면, 그보다 먼저 처리되는 플레이어의 공격에 맞은 몬스터가 회복하지 못한 채 다시 쫓는다.
		void 		OnArrived();
		// 몬스터가 쓴 스킬이 승인되면 부른다. 이동 잠금은 이미 걸려 있다. 거절되면 부르지 않으므로 추적 상태로 남는다.
		void 		OnSkillUsed();

	private:
		// 몬스터가 지금 하는 일이다.
		enum class EMonsterState
		{
			Idle,		// 대기: 스폰된 자리에 서서 인식 범위에 들어온 플레이어를 찾는다
			Chase,		// 추적: 대상에게 스킬을 쓸 자리까지 가서 쓴다
			Attack,		// 공격: 쓴 스킬이 끝날 때까지 서 있는다. 대상은 추적할 때와 같다
			Return		// 귀환: 스폰된 자리로 돌아간다. 가는 동안에도 인식 범위에 들어온 플레이어를 찾는다
		};

		void 		updateIdle(uint32 &remainingActionCount);
		void 		updateChase(double tickSeconds, uint32 &remainingActionCount);
		// 공격이 끝나면 다음 스킬을 뽑고 같은 프레임에 추적을 이어 간다.
		void 		updateAttack(double tickSeconds, uint32 &remainingActionCount);
		void 		updateReturn(uint32 &remainingActionCount);

		// 대기, 추적, 귀환은 아래 세 함수로만 시작한다. 추적을 시작할 때는 대상과 쓸 스킬을 항상 함께 정한다.
		// 공격은 스킬이 승인됐을 때(OnSkillUsed) 시작하고, 끝나면 같은 대상을 다시 추적한다(updateAttack).
		// - 스폰된 자리에 서 있을 때만 부른다. 싸우다 깎인 체력을 모두 채운다.
		void 		startIdle();
		// - 새 대상에게 가는 첫 길은 행동 간격을 기다리지 않고 찾는다.
		void 		startChase(NetEntityId targetId);
		// - 걷는 중이면 그 자리에 선다. 돌아갈 길은 다음 행동 때 찾는다.
		void 		startReturn();
		// 다음에 쓸 스킬을 뽑는다. 스킬마다 닿는 거리가 다르므로 대상 둘레의 설 자리와 길도 새로 정하게 한다.
		void 		prepareSkill();

		// 행동을 지금 해도 되는지 본다. 이 프레임의 남은 행동이 있고, 이 몬스터의 다음 행동 시각이 지났어야 한다.
		// 다음 행동 시각은 행동할 때마다 간격(GlobalKey 3) 뒤로 잡는다. 스킬을 뽑은 뒤의 첫 길과, 길 끝에서 대상이 멀어져 이어 가는 길은
		// 부르기 전에 이 시각을 지금으로 당겨 간격을 기다리지 않는다.
		// true면 행동 하나를 쓴 것이므로 바로 행동한다. false면 다음 프레임에 다시 묻는다.
		[[nodiscard]]
		bool 		tryStartAction(uint32 &remainingActionCount);
		// 대상에게 스킬을 쓸 자리까지 다가간다. 충분히 가까워졌으면 선다. 매 프레임 부른다.
		// 서 있거나 가던 길을 그대로 가면 되면 false, 길을 새로 찾아야 하면 true다. 길은 부르는 쪽이 walkToTarget으로 찾는다.
		// - reachCm: 뽑아 둔 스킬이 닿는 거리다. approachCm: 걸어가서 멈추는 거리다.
		[[nodiscard]]
		bool 		approachTarget(GameCoreLib::Geometry::SCoord2D targetPosition, double reachCm, double approachCm, double tickSeconds);
		// 길을 새로 찾아, 대상의 자리(targetPosition)에서 approachCm만큼 떨어진 곳으로 걷는다. 대상 둘레의 어느 쪽인지는 몬스터마다 다르다(m_approachAngle).
		// 그곳이 땅 밖이면 가까운 땅으로 옮긴다.
		// 옮긴 곳에서 스킬이 닿지 않거나(reachCm보다 멀거나) 그곳이 돌아가야 하는 곳이면 대상의 자리로 걷는다.
		void 		walkToTarget(GameCoreLib::Geometry::SCoord2D targetPosition, double reachCm, double approachCm);
		// 뽑아 둔 스킬을 대상에게 쓴다. 스킬이 닿는 자리에 서 있을 때 매 프레임 부른다. 재사용 대기 중이면 아무 일도 없다.
		// 쓸 수 있게 되면 행동 간격을 기다리지 않고 바로 쓴다. 한 프레임의 행동 수에는 센다.
		void 		tryUseSkill(GameCoreLib::Geometry::SCoord2D targetPosition, uint32 &remainingActionCount);

		// 쫓는 대상이다. 이 맵에 없거나(나갔거나 연결이 끊김) 죽었으면 nullptr이다.
		[[nodiscard]]
		const CUnit 				*findTarget() const;
		// 추적하거나 공격하던 중에 보는 플레이어가 없어져 1초 넘게 멈춰 있었다.
		// 이런 추적을 이으면, 다른 맵에 갔다가 돌아온 대상(ID가 그대로다)을 아무리 멀어도 다시 쫓아간다. 공격을 이으면 오래전의 시전이 발동한다.
		[[nodiscard]]
		bool 						isChaseInterrupted() const noexcept;
		// 대상의 옆자리(destination)가 벽 반대편처럼 한참 돌아가야 하는 곳인지 본다.
		// 트인 곳이면 대상을 거쳐 가도 reachCm만큼만 더 걸으면 되므로, 그보다 더 걸어야 하면 돌아가는 것이다.
		[[nodiscard]]
		bool 						isDetour(GameCoreLib::Geometry::SCoord2D destination, GameCoreLib::Geometry::SCoord2D targetPosition,
										double reachCm) const;
		// 지금 자리에서 destination까지 길을 따라 걷는 거리(cm)다. destination은 CNavMesh::ProjectPoint로 고른 점이어야 한다.
		[[nodiscard]]
		double 						getWalkDistanceCm(GameCoreLib::Geometry::SCoord2D destination) const;
		// 스폰된 자리에서 추적 한계(Monster 표의 ChaseRangeCm)보다 멀리 나와 있다.
		[[nodiscard]]
		bool 						isBeyondChaseRange() const noexcept;
		// playerPosition에 있는 플레이어를 새로 쫓기 시작해도 되는지 본다. 이미 쫓고 있는 대상에게는 쓰지 않는다.
		// 플레이어가 사냥 영역 안에 있고, 몬스터의 자리와 거기까지 가는 길이 모두 추적 한계 안에 있어야 한다.
		[[nodiscard]]
		bool 						canStartChase(GameCoreLib::Geometry::SCoord2D playerPosition) const;
		// 인식 범위(Monster 표의 DetectRangeCm)에 몸이 걸치고 새로 쫓아도 되는 플레이어 중 가장 가까운 플레이어다. 죽은 플레이어는 뺀다.
		[[nodiscard]]
		std::optional<NetEntityId> 	findNearestPlayer() const;
		// 이 몬스터의 스킬(MonsterSkill 표) 중 하나를 비중(Weight)에 따라 뽑는다. 뽑은 스킬이 재사용 대기 중이면 가장 먼저 쓸 수 있는 스킬로 바꾼다.
		[[nodiscard]]
		const GameData::Server::Skill::SSkillRow 	*pickSkill() const;

	private:
		CMonster 											&m_owner;
		const GameData::Server::Monster::SMonsterRow 		&m_data;
		// 스폰된 자리다. 땅 위의 정수 cm 좌표다.
		const GameCoreLib::Geometry::SCoord2D 				m_spawnPosition;
		EMonsterState 										m_state = EMonsterState::Idle;
		TimePoint 											m_nextActionAt;

		// 아래 다섯은 추적하거나 공격할 때만 쓴다.
		// - 추적을 시작했거나, 추적이나 공격을 마지막으로 이어 간 시각이다.
		TimePoint 											m_lastChaseAt;
		// - 대상은 다음 프레임에 맵에서 사라질 수 있으므로 포인터가 아니라 ID로 기억한다.
		NetEntityId 										m_targetId{};
		// - 대상에게 쓰려고 미리 뽑아 둔 스킬이다. 이 스킬이 닿는 거리까지 다가간다.
		const GameData::Server::Skill::SSkillRow 			*m_pSkill{};
		// - 마지막으로 길을 찾을 때 대상이 있던 자리다. 걷는 동안 대상이 여기서 멀어지면 길을 다시 찾는다.
		//   스킬을 뽑은 뒤 갈 길을 아직 찾지 않았으면 비어 있다.
		std::optional<GameCoreLib::Geometry::SCoord2D> 		m_pathTargetPosition;
		// - 대상 둘레의 어느 쪽에 설지다. 대상에서 본 방향(라디안)이고, 스킬을 뽑은 뒤 첫 길을 찾을 때 한 번 뽑는다.
		//   길을 다시 찾아도 바꾸지 않는다. 바꾸면 대상 둘레를 빙빙 돈다. 아직 뽑지 않았으면 비어 있다.
		std::optional<double> 								m_approachAngle;
	};
}
