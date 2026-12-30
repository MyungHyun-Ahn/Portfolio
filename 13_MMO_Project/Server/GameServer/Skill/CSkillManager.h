#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Skill
{
	// 한 객체의 스킬 상태를 관리하고 스킬 요청을 처리한다.
	// 서버에 하나 있는 클래스가 아니라, 스킬을 쓰는 객체(CUnit)가 하나씩 갖는다.
	// 시전자가 캐릭터인지 몬스터인지는 모른다. 종류마다 다른 부분은 소유 객체의 가상 함수(CUnit::GetEnemyType 등)로 묻는다.
	// 맵의 기능은 소유 객체가 가리키는 맵(CObject::GetMap)으로 쓴다. 섹터와 송신은 맵이 맡고, 이 클래스는 서버와 섹터를 모른다.
	// 소유 객체를 가진 맵의 워커에서만 호출한다.
	class CSkillManager final
	{
	public:
		// owner는 이 매니저를 멤버로 가진 객체다.
		explicit CSkillManager(Object::CUnit &owner) noexcept
			: m_owner(owner)
		{
		}

		// 객체가 하나씩 갖는 상태다. 복사하면 같은 객체의 재사용 대기가 두 벌이 되므로 막는다.
		CSkillManager(const CSkillManager &) = delete;
		CSkillManager &operator=(const CSkillManager &) = delete;
		CSkillManager(CSkillManager &&) = delete;
		CSkillManager &operator=(CSkillManager &&) = delete;

		// 소유 객체가 스킬을 쓴다. 누가 쓰든 이 함수 하나로 들어온다. 요청 내용은 ReqSkill 패킷의 구조체를 그대로 쓴다.
		// 검사하고 결과를 소유 객체에 알린다(CUnit::OnSkillResult. 캐릭터는 ResSkill을 보낸다). 승인이면 시전 시간이 없는 스킬은 바로 발동(발동 통지, 피해)하고,
		// 있는 스킬은 시전을 시작한다(NotiSkillCast). 시전은 OnUpdate가 끝나는 시각에 발동한다.
		// - false면 호출부가 연결을 끊는다: 잘못된 요청(소유 객체가 입장 대기 중, AutoTarget 목록의 개수 초과나 중복)이거나
		//   요청자에게 응답을 보내지 못했다.
		// - Target·AutoTarget과 NonTarget 즉발·지속 범위·투사체 스킬을 처리한다.
		[[nodiscard]]
		bool UseSkill(const Game::SReqSkill &request);
		// 맵 프레임의 스킬 갱신 단계(이동과 섹터 반영 다음)에서 부른다. 끝나는 시각이 지난 시전을 발동하고, 스킬 객체를 갱신한다.
		// tickSeconds는 투사체가 한 스텝 움직일 시간이다(플레이어 이동과 같은 프레임 간격).
		void OnUpdate(double tickSeconds);
		// 스킬의 재사용 대기가 끝나는 시각이다. 쓴 적 없는 스킬은 처음 값(과거)이다.
		[[nodiscard]]
		TimePoint GetReadyAt(uint32 skillId) const noexcept;
		// 시전 중인지 본다. 끝나는 시각이 지났어도 OnUpdate가 발동하기 전이면 시전 중이다.
		[[nodiscard]]
		bool IsCasting() const noexcept;
		// 진행 중인 시전을 지운다. 발동하지 않고 재사용 대기는 돌려주지 않는다. 시전 중이 아니면 아무 일도 없다.
		// 시전을 끊는 경로는 이 함수 하나다. (지금은 플레이어가 맵을 떠날 때와, 보는 플레이어가 없어 멈춰 있던 몬스터가 다시 움직일 때. 이후 기절 같은 효과)
		void CancelCast() noexcept;
		// 이 매니저가 만든 스킬 객체(지속 범위, 투사체)를 모두 맵에서 빼고(NotiDespawn) 버린다.
		// 피해 계산에 시전자가 필요하므로 시전자가 맵을 떠날 때 부른다. 소유 객체가 아직 맵에 있을 때 부른다.
		void RemoveSkillObjects();
		// 판정을 통과한 대상들에게 타수만큼 피해를 주고 알린다. 피해 통지는 맞은 대상의 위치를 보는 플레이어가 받고, 같은 섹터의 대상끼리 묶는다.
		// 체력이 0이 된 대상은 통지를 모두 보낸 뒤 죽인다. 몬스터는 맵에서 빼고, 캐릭터는 남긴다.
		// 즉발 스킬의 발동과, 이 매니저가 가진 스킬 객체(CSkillObject::UpdateSkill)가 부른다. 소유 객체가 맵에 있을 때만 부른다.
		void ApplyHits(const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
			const std::vector<Object::CUnit *> &targets);

	private:
		// 요청을 검사한다. 쓸 수 있으면 Success, 아니면 거절 사유다. 아무것도 바꾸지 않는다.
		// - pSkill: 요청한 스킬의 Skill 표 행. 표에 없으면 nullptr이고 UnknownSkill이다.
		// 맞을 대상은 여기서 정하지 않는다. 발동할 때 activate가 그때의 상태로 찾는다.
		[[nodiscard]]
		GameData::EResultCode 	checkSkill(const Game::SReqSkill &request, TimePoint now,
								const GameData::Server::Skill::SSkillRow *pSkill) const;
		// 진행 중인 시전을 비우고 발동한다. 시전 중일 때만 부른다.
		void 					completeCast();
		// 스킬을 소유 객체의 맵에서 발동한다. 즉시 스킬과 시전 완료가 같이 쓴다. origin은 승인할 때 고정한 기준점(시전자의 서버 좌표)이다.
		// 맞을 대상을 지금 상태로 다시 찾고, 발동 통지(NotiSkill)를 보낸 뒤 피해를 준다.
		// 소유 객체가 맵에 있을 때만 부른다. 시전은 맵을 떠날 때 끊기므로(CCharacter::OnLeaveMap) 시전 완료도 맵 안에서 일어난다.
		void 					activate(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
								GameCoreLib::Geometry::SCoord2D origin);
		// 스킬의 대상 후보를 찾는다. 소유 객체가 때릴 수 있는 종류이고, 보이고, 살아 있어야 한다. 아니면 nullptr이다. 사거리와 범위는 보지 않는다.
		[[nodiscard]]
		Object::CUnit	*findTarget(NetEntityId targetId) const;
		// AutoTarget 요청의 목록에서 맞을 대상을 찾는다. 후보가 아니거나 범위 밖인 대상만 빼고 목록의 순서를 지킨다.
		// 범위는 origin(승인할 때 고정한 기준점)에 놓는다. checkSkill이 승인한 요청만 넘긴다(범위를 만들 수 있다).
		[[nodiscard]]
		std::vector<Object::CUnit *>	findAutoTargets(const GameData::Server::Skill::SSkillRow &skill,
													const Game::SReqSkill &request, GameCoreLib::Geometry::SCoord2D origin) const;
		// NonTarget 즉발 스킬의 대상을 찾는다. 범위를 origin(승인할 때 고정한 기준점)에 놓고, 시야와 상관없이 때릴 수 있는 종류의 살아 있는 대상 중
		// 몸이 범위에 걸치는 것을 순회 순서대로 MaxTargetCount까지 고른다. 상한을 넘으면 어느 대상이 맞는지는 정하지 않는다. 허용 오차는 쓰지 않는다.
		// checkSkill이 승인한 요청만 넘긴다(범위를 만들 수 있다).
		[[nodiscard]]
		std::vector<Object::CUnit *>	findAreaTargets(const GameData::Server::Skill::SSkillRow &skill,
													const Game::SReqSkill &request, GameCoreLib::Geometry::SCoord2D origin) const;
		// Target 대상의 몸이 origin에서 사거리 안에 걸친다. 소유 객체의 허용 오차(CUnit::GetSkillRangeToleranceCm)만큼 봐준다.
		// 승인(시전자의 지금 좌표)과 발동(승인할 때 고정한 기준점)이 같이 쓴다.
		[[nodiscard]]
		bool 					isInCastRange(const GameData::Server::Skill::SSkillRow &skill, GameCoreLib::Geometry::SCoord2D origin,
								const Object::CUnit &target) const noexcept;
		// 요청에 실린 조준점이다.
		[[nodiscard]]
		static GameCoreLib::Geometry::SCoord2D 	getAim(const Game::SReqSkill &request) noexcept;
		// AutoTarget 목록이 MaxTargetCount 이하이고 같은 ID가 두 번 들어 있지 않다.
		[[nodiscard]]
		static bool 				isValidTargetIds(const GameData::Server::Skill::SSkillRow &skill,
								const std::vector<uint64> &targetIds) noexcept;
		// 지속 범위를 고정한 범위의 기준점에 놓는다(NotiSpawn, 시전자도 받는다). 피해는 놓은 뒤 장판의 틱(CAreaEffect::UpdateSkill)이 준다.
		// 기준점이 맵 밖이면(맵 가장자리에서 조준점에 놓는 범위) 놓지 않는다. 빈 곳에 쓴 것과 같다.
		void 					enterAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
								GameCoreLib::Geometry::SCoord2D origin);
		// 투사체를 시전자 위치(origin)에서 조준점 방향으로 쏜다(NotiSpawn, 시전자도 받는다). 목적지는 사거리 끝이고, 맵 경계나 벽에 먼저 닿으면 거기까지다.
		// checkSkill이 승인한 요청만 넘긴다(조준점이 origin과 달라 방향이 있다).
		void 					enterProjectile(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
								GameCoreLib::Geometry::SCoord2D origin);
		// 새로 만든 스킬 객체를 맵에 넣고(NotiSpawn, 시전자도 받는다) 목록에 더한다. 맵에 넣지 못하면 버린다.
		void 					enterSkillObject(CSkillObjectPtr spSkillObject);
		// 스킬 객체를 만든 순서대로 갱신하고(CSkillObject::UpdateSkill), 끝난 것은 맵에서 빼고(NotiDespawn) 버린다.
		// 순서는 전투 결과에 영향을 준다. 먼저 만든 객체가 먼저 맞히고, 그 피해로 죽은 대상은 뒤 객체가 맞히지 못한다.
		// 종류(장판, 투사체)에 따른 일은 각 객체가 한다. 객체마다 갱신과 피해를 이어서 하므로 앞 객체가 죽인 대상은 뒤 객체의 겹침에서 빠진다.
		void 					updateSkillObjects(double tickSeconds);

	private:
		// 진행 중인 시전이다. 발동할 때 필요한 값을 승인할 때 고정해 둔다.
		struct SCast
		{
			// 요청 내용(요청 번호, 스킬, 조준점, 대상)이다.
			Game::SReqSkill 							m_request;
			const GameData::Server::Skill::SSkillRow 	*m_pSkill;
			TimePoint 									m_endsAt;
			// 승인할 때의 시전자 서버 좌표다. 범위와 사거리의 기준점이다.
			GameCoreLib::Geometry::SCoord2D					m_origin;
		};

	private:
		Object::CUnit 							&m_owner;
		// 스킬 ID별 다음 사용 가능 시각이다. 쓴 적 없는 스킬은 없다.
		std::unordered_map<uint32, TimePoint> 	m_readyAtBySkill;
		// 진행 중인 시전이다. 없으면 시전 중이 아니다.
		std::optional<SCast> 					m_cast;
		// 이 매니저가 만들어 맵에 놓은 스킬 객체(지속 범위, 투사체)다. 만든 순서다. 맵(섹터)과 함께 갖는다.
		// 할 일이 끝나거나(UpdateSkill이 Finished) 시전자가 맵을 떠나면 뺀다.
		std::vector<CSkillObjectPtr> 			m_skillObjects;
	};
}
