#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer
{
	// 한 객체의 스킬 상태를 관리하고 스킬 요청을 처리한다.
	// 서버에 하나 있는 클래스가 아니라, 스킬을 쓰는 객체가 하나씩 갖는다(지금은 CCharacter).
	// 맵의 기능은 소유 객체가 가리키는 맵(CObject::GetMap)으로 쓴다. 섹터와 송신은 맵이 맡고, 이 클래스는 서버와 섹터를 모른다.
	// 소유 객체를 가진 맵의 워커에서만 호출한다.
	class CSkillManager final
	{
	public:
		using TimePoint = std::chrono::steady_clock::time_point;

		// owner는 이 매니저를 멤버로 가진 객체다.
		explicit CSkillManager(CCharacter &owner) noexcept
			: m_owner(owner)
		{
		}

		// 객체가 하나씩 갖는 상태다. 복사하면 같은 객체의 재사용 대기가 두 벌이 되므로 막는다.
		CSkillManager(const CSkillManager &) = delete;
		CSkillManager &operator=(const CSkillManager &) = delete;
		CSkillManager(CSkillManager &&) = delete;
		CSkillManager &operator=(CSkillManager &&) = delete;

		// 소유 객체가 스킬을 쓴다. 누가 쓰든 이 함수 하나로 들어온다. 요청 내용은 ReqSkill 패킷의 구조체를 그대로 쓴다.
		// 검사하고 결과를 ResSkill로 알린 뒤, 승인이면 효과(발동 통지, 피해)까지 낸다.
		// - false면 호출부가 연결을 끊는다: 소유 객체가 입장 대기 중이거나(잘못된 요청) 요청자에게 응답을 보내지 못했다.
		// - 지금은 시전 시간이 없는 Target 스킬만 처리한다. 그 밖의 스킬은 거절한다.
		[[nodiscard]]
		bool UseSkill(const Game::SReqSkill &request, TimePoint now);

	private:
		// 요청을 검사한다. 쓸 수 있으면 Success, 아니면 거절 사유다. 아무것도 바꾸지 않는다.
		// - outpSkill: Skill 표의 행. 표에 없으면 nullptr이다.
		// - outpTarget: 맞을 대상. Success인데 nullptr이면 승인하고 빗나가는 경우다(대상이 맵에 없거나 보이지 않음).
		[[nodiscard]]
		GameData::EResultCode 	checkSkill(CMap &map, const Game::SReqSkill &request, TimePoint now,
								const GameData::Server::Skill::SSkillRow *&outpSkill, CMonster *&outpTarget) const;
		// Target 스킬의 대상을 찾는다. 소유 객체에게 보이는 살아 있는 몬스터가 아니면 nullptr이다. 사거리는 보지 않는다.
		[[nodiscard]]
		CMonster 				*findTarget(CMap &map, NetEntityId targetId) const;
		// 판정을 통과한 대상들에게 피해를 주고 알린다. 피해 통지는 맞은 대상의 위치를 보는 플레이어가 받는다.
		void 					applyHits(CMap &map, const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
								const std::vector<CMonster *> &targets);

	private:
		CCharacter 								&m_owner;
		// 스킬 ID별 다음 사용 가능 시각이다. 쓴 적 없는 스킬은 없다.
		std::unordered_map<uint32, TimePoint> 	m_readyAtBySkill;
	};
}
