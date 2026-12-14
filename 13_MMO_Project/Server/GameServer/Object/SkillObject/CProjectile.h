#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::SkillObject
{
	// 투사체다. 시전자 위치에서 조준점 방향으로 Skill 표의 속도로 날아가고, 목적지(사거리 끝이나 맵 경계)에 닿으면 사라진다.
	// 섹터에 등록되는 객체라 다른 객체처럼 NotiSpawn·NotiDespawn으로 나타나고 사라진다. 진행은 스폰의 이동 상태(목적지)로 전달된다.
	// 값, 이동과 겹침 감지만 가진다. 이동·피해·수명은 만든 시전자의 CSkillManager가 정한다.
	// - 트리거 모양은 갱신마다 그 프레임에 지나간 구간(캡슐)이다. 겹침 시작 알림으로 새로 들어온 대상의 ID만 모아 두고,
	//   매니저가 갱신 뒤에 가져가 가까운 순으로 맞힌다(알림 안에서는 피해를 주지 않는다).
	// 맵 워커에서만 쓴다.
	class CProjectile final : public CObject, public Object::Component::ITriggerHandler
	{
	public:
		// start는 시전을 승인할 때 고정한 시전자 좌표다. 만든 뒤 StartMove로 목적지를 주고 맵에 넣는다.
		// 남은 관통 수는 Skill 표의 MaxTargetCount에서 시작한다.
		CProjectile(const GameData::Server::Skill::SSkillRow &skill, GameCoreLib::Math::SCoord2D start, NetEntityId casterId, uint32 requestId);

		[[nodiscard]]
		const GameData::Server::Skill::SSkillRow &GetSkill() const noexcept;
		// 이 투사체를 쏜 요청의 번호다. 투사체의 피해 통지에도 이 번호를 싣는다.
		[[nodiscard]]
		uint32 					GetRequestId() const noexcept;
		[[nodiscard]]
		Object::Component::CTriggerComponent	&GetTrigger() noexcept;
		// 마지막으로 가져간 뒤 겹침 시작 알림으로 들어온 대상의 ID를 넘기고 비운다. 순서는 알림 순서(섹터 순회 순서)다.
		[[nodiscard]]
		NetEntityIdVec 			TakeEnteredIds() noexcept;
		// 더 맞힐 수 있는 대상 수(관통 수)다. 0이 되면 매니저가 맵에서 뺀다.
		[[nodiscard]]
		uint32 					GetRemainingHitCount() const noexcept;
		// 맞힌 수만큼 남은 관통 수를 줄인다. 남은 수 이하만 넘긴다.
		void 					ConsumeHits(uint32 hitCount) noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr 	MakeSpawnData() const override;

		// 새로 들어온 대상을 모아 둔다. 끝 알림에는 하는 일이 없다.
		void OnTriggerEnter(NetEntityId targetId) override;
		void OnTriggerExit(NetEntityId targetId) override;

	private:
		// Skill 표의 투사체 속도다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		// Skill 표의 행이다. 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Skill::SSkillRow *const 	m_pSkill;
		const NetEntityId 									m_casterId;
		const uint32 										m_requestId;
		uint32 												m_remainingHitCount;
		Object::Component::CTriggerComponent				m_trigger;
		// 이번 갱신에서 겹침이 시작된 대상이다. 매니저가 TakeEnteredIds로 가져간다.
		NetEntityIdVec 										m_enteredIds;
	};
}
