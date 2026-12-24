#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::SkillObject
{
	// 지속 범위(장판)다. 놓인 자리에 고정되어 지속 시간 동안 남고, 틱 간격마다 겹친 대상에게 피해가 난다.
	// 공통(스킬 행, 시전자, 요청 번호, 트리거, 소유)은 CSkillObject에 있다.
	// 겹침의 시작과 끝에는 아직 하는 일이 없다(CSkillObject의 기본 구현). 들어오면 느려지는 것처럼 범위에 드나들 때 거는 효과를 넣을 자리다.
	// 맵 워커에서만 쓴다.
	class CAreaEffect final : public CSkillObject
	{
	public:
		// area는 시전을 승인할 때 고정한 범위다. 객체의 좌표는 범위의 기준점이다.
		// 만든 시각부터 지속 시간을 재고, 첫 틱은 만든 시각이다.
		CAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const GameCoreLib::Geometry::SShape &area,
			GameData::EObjectType targetType, NetEntityId casterId, uint32 requestId, int32 aimXCm, int32 aimYCm);

		[[nodiscard]]
		Game::SObjectDataUPtr 	MakeSpawnData() const override;

		// 끝났으면 피해 없이 Finished다(지속 5초, 틱 1초면 0~4초에 5번).
		// 아니면 겹침을 갱신하고, 틱 시각이 지났으면 지금 겹친 대상에게 순회 순서대로 MaxTargetCount까지 피해를 준다.
		[[nodiscard]]
		EUpdateResult 			UpdateSkill(Skill::CSkillManager &manager, Map::CMap &map, double tickSeconds) override;

	private:
		// 틱 시각이 지났으면 다음 틱을 예정 시각 + 틱 간격으로 미루고 true를 반환한다.
		// 실제로 처리한 시각이 아니라 예정 시각에 더하므로 프레임 지연이 쌓이지 않는다.
		[[nodiscard]]
		bool 					consumeTick(TimePoint now) noexcept;
		// 움직이지 않는다.
		[[nodiscard]]
		double 					getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// 놓을 때의 조준점이다. 방향이 있는 모양의 방향을 정한다. 스폰 통지에 싣는다.
		const int32 			m_aimXCm;
		const int32 			m_aimYCm;
		// 다음 틱 시각이다. 만든 시각에서 시작한다.
		TimePoint 				m_nextTickAt;
		// 지속 시간이 끝나는 시각이다. 이 시각부터는 틱이 나지 않고 사라진다.
		const TimePoint 		m_endsAt;
	};
}
