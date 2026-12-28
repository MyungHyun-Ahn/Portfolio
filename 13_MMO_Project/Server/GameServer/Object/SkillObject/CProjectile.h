#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::SkillObject
{
	// 투사체다. 시전자 위치에서 조준점 방향으로 Skill 표의 속도로 날아가고, 목적지(사거리 끝, 벽 앞, 맵 경계)에 닿으면 사라진다.
	// 진행은 스폰의 이동 상태(목적지)로 전달된다. 공통(스킬 행, 시전자, 요청 번호, 트리거, 소유)은 CSkillObject에 있다.
	// - 트리거 모양은 갱신마다 그 프레임에 지나간 구간(캡슐)이다. 겹침 시작 알림으로 새로 들어온 대상의 ID만 모아 두고,
	//   트리거 갱신 뒤에 가까운 순으로 맞힌다(알림 안에서는 피해를 주지 않는다).
	// 맵 워커에서만 쓴다.
	class CProjectile final : public CSkillObject
	{
	public:
		// start는 시전을 승인할 때 고정한 시전자 좌표다. 만든 뒤 StartMove로 목적지를 주고 맵에 넣는다.
		// 남은 관통 수는 Skill 표의 MaxTargetCount에서 시작한다.
		CProjectile(const GameData::Server::Skill::SSkillRow &skill, GameCoreLib::Geometry::SCoord2D start,
			GameData::EObjectType targetType, NetEntityId casterId, uint32 requestId);

		[[nodiscard]]
		Game::SObjectDataUPtr 	MakeSpawnData() const override;

		// 한 스텝 움직이고, 지나간 구간에 새로 들어온 대상을 맞힌다. 관통 수를 다 썼으면 섹터를 옮기지 않고 Finished다.
		// 아니면 섹터가 바뀌었을 때 옮기고, 목적지에 닿았으면 Finished다.
		[[nodiscard]]
		EUpdateResult 			UpdateSkill(Skill::CSkillManager &manager, Map::CMap &map, double tickSeconds) override;

		// 새로 들어온 대상을 모아 둔다.
		void OnTriggerEnter(NetEntityId targetId) override;
		// 벽에 가려 맞히지 못한 채 벗어난 대상을 뺀다. 그 사이에 죽거나 맵을 떠난 대상도 여기로 온다.
		void OnTriggerExit(NetEntityId targetId) override;

	private:
		// 겹침에 들어왔고 벽에 가리지 않은 대상을 이번에 지나간 구간(segment)에서 몸이 먼저 닿은 순으로 남은 관통 수만큼 맞힌다.
		// 트리거를 갱신한 바로 뒤에 부른다.
		void 					hitEnteredTargets(Skill::CSkillManager &manager, const Map::CMap &map,
								const GameCoreLib::Geometry::SShape &segment);
		// 이번에 지나간 구간(segment)에서 대상과 가장 가까운 점과 대상의 중심 사이에 벽(걸을 수 없는 곳)이 있으면 true다.
		[[nodiscard]]
		bool 					isBehindWall(const Map::CMap &map, const GameCoreLib::Geometry::SShape &segment,
								const Object::CUnit &target) const;
		// Skill 표의 투사체 속도다.
		[[nodiscard]]
		double 					getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// 더 맞힐 수 있는 대상 수(관통 수)다. 0이 되면 맵에서 빠진다.
		uint32 					m_remainingHitCount;
		// 겹쳐 있지만 아직 맞히지 않은 대상이다. 이번 갱신에 들어왔거나 벽에 가려 있다. 겹침이 끝나면 뺀다.
		NetEntityIdVec 			m_enteredIds;
	};
}
