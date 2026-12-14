#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::SkillObject
{
	// 지속 범위(장판)다. 놓인 자리에 고정되어 지속 시간 동안 남고, 틱 간격마다 겹친 몬스터에게 피해가 난다.
	// 섹터에 등록되는 객체라 다른 객체처럼 NotiSpawn·NotiDespawn으로 나타나고 사라진다. 놓은 시전자도 받는다.
	// 값과 겹침 감지만 가진다. 피해를 정하고 주는 것은 만든 시전자의 CSkillManager가 한다(소유와 갱신도 그 매니저).
	// 맵 워커에서만 쓴다.
	class CAreaEffect final : public CObject, public Object::Component::ITriggerHandler
	{
	public:
		// area는 시전을 승인할 때 고정한 범위다. 객체의 좌표는 범위의 기준점이다.
		// createdAt(만든 시각)부터 지속 시간을 재고, 첫 틱은 만든 시각이다.
		CAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const GameCoreLib::Combat::SHitArea &area, NetEntityId casterId,
			uint32 requestId, int32 aimXCm, int32 aimYCm, TimePoint createdAt);

		[[nodiscard]]
		const GameData::Server::Skill::SSkillRow &GetSkill() const noexcept;
		// 이 장판을 만든 요청의 번호다. 장판의 피해 통지에도 이 번호를 싣는다.
		[[nodiscard]]
		uint32 					GetRequestId() const noexcept;
		// 지속 시간이 끝나는 시각이다. 이 시각부터는 틱이 나지 않고 사라진다.
		[[nodiscard]]
		TimePoint 				GetEndsAt() const noexcept;
		// 틱 시각이 지났으면 다음 틱을 예정 시각 + 틱 간격으로 미루고 true를 반환한다.
		// 실제로 처리한 시각이 아니라 예정 시각에 더하므로 프레임 지연이 쌓이지 않는다.
		[[nodiscard]]
		bool 					ConsumeTick(TimePoint now) noexcept;
		[[nodiscard]]
		Object::Component::CTriggerComponent	&GetTrigger() noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr 	MakeSpawnData() const override;

		// 겹침의 시작과 끝에는 아직 하는 일이 없다. 들어오면 느려지는 것처럼 범위에 드나들 때 거는 효과를 넣을 자리다.
		void OnTriggerEnter(NetEntityId targetId) override;
		void OnTriggerExit(NetEntityId targetId) override;

	private:
		// 움직이지 않는다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// Skill 표의 행이다. 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Skill::SSkillRow *const 	m_pSkill;
		const NetEntityId 									m_casterId;
		const uint32 										m_requestId;
		// 놓을 때의 조준점이다. 방향이 있는 모양의 방향을 정한다. 스폰 통지에 싣는다.
		const int32 										m_aimXCm;
		const int32 										m_aimYCm;
		const TimePoint 									m_endsAt;
		TimePoint 											m_nextTickAt;
		Object::Component::CTriggerComponent				m_trigger;
	};
}
