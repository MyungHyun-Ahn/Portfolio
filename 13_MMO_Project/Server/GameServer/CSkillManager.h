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
		// - false면 호출부가 연결을 끊는다: 잘못된 요청(소유 객체가 입장 대기 중, AutoTarget 목록의 개수 초과나 중복)이거나
		//   요청자에게 응답을 보내지 못했다.
		// - 지금은 시전 시간이 없는 Target·AutoTarget 스킬만 처리한다. 그 밖의 스킬은 거절한다.
		[[nodiscard]]
		bool UseSkill(const Game::SReqSkill &request);

	private:
		// 요청을 검사한다. 쓸 수 있으면 Success, 아니면 거절 사유다. 아무것도 바꾸지 않는다.
		// - pSkill: 요청한 스킬의 Skill 표 행. 표에 없으면 nullptr이고 UnknownSkill이다.
		// - outpTarget: Target 스킬의 맞을 대상. Success인데 nullptr이면 승인하고 빗나가는 경우다(대상이 맵에 없거나 보이지 않음).
		//   AutoTarget은 채우지 않는다. 목록의 대상은 승인한 뒤 findAutoTargets가 찾는다.
		[[nodiscard]]
		GameData::EResultCode 	checkSkill(CMap &map, const Game::SReqSkill &request, TimePoint now,
								const GameData::Server::Skill::SSkillRow *pSkill, CMonster *&outpTarget) const;
		// 스킬의 대상 후보를 찾는다. 소유 객체에게 보이는 살아 있는 몬스터가 아니면 nullptr이다. 사거리와 범위는 보지 않는다.
		[[nodiscard]]
		CMonster 				*findTarget(CMap &map, NetEntityId targetId) const;
		// AutoTarget 요청의 목록에서 맞을 대상을 찾는다. 후보가 아니거나 범위 밖인 대상만 빼고 목록의 순서를 지킨다.
		// checkSkill이 승인한 요청만 넘긴다(범위를 만들 수 있다).
		[[nodiscard]]
		std::vector<CMonster *> 	findAutoTargets(CMap &map, const GameData::Server::Skill::SSkillRow &skill,
								const Game::SReqSkill &request) const;
		// AutoTarget 목록이 MaxTargetCount 이하이고 같은 ID가 두 번 들어 있지 않다.
		[[nodiscard]]
		static bool 				isValidTargetIds(const GameData::Server::Skill::SSkillRow &skill,
								const std::vector<uint64> &targetIds) noexcept;
		// 판정을 통과한 대상들에게 피해를 주고 알린다. 피해 통지는 맞은 대상의 위치를 보는 플레이어가 받고, 같은 섹터의 대상끼리 묶는다.
		// 체력이 0이 된 대상은 통지를 모두 보낸 뒤 죽이고 맵에서 뺀다.
		void 					applyHits(CMap &map, const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
								const std::vector<CMonster *> &targets);

	private:
		CCharacter 								&m_owner;
		// 스킬 ID별 다음 사용 가능 시각이다. 쓴 적 없는 스킬은 없다.
		std::unordered_map<uint32, TimePoint> 	m_readyAtBySkill;
	};
}
