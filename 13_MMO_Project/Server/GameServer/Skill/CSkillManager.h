#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Skill
{
	// 한 객체의 스킬 상태를 관리하고 스킬 요청을 처리한다.
	// 서버에 하나 있는 클래스가 아니라, 스킬을 쓰는 객체가 하나씩 갖는다(지금은 CCharacter).
	// 맵의 기능은 소유 객체가 가리키는 맵(CObject::GetMap)으로 쓴다. 섹터와 송신은 맵이 맡고, 이 클래스는 서버와 섹터를 모른다.
	// 소유 객체를 가진 맵의 워커에서만 호출한다.
	class CSkillManager final
	{
	public:
		// owner는 이 매니저를 멤버로 가진 객체다.
		explicit CSkillManager(Object::Character::CCharacter &owner) noexcept
			: m_owner(owner)
		{
		}

		// 객체가 하나씩 갖는 상태다. 복사하면 같은 객체의 재사용 대기가 두 벌이 되므로 막는다.
		CSkillManager(const CSkillManager &) = delete;
		CSkillManager &operator=(const CSkillManager &) = delete;
		CSkillManager(CSkillManager &&) = delete;
		CSkillManager &operator=(CSkillManager &&) = delete;

		// 소유 객체가 스킬을 쓴다. 누가 쓰든 이 함수 하나로 들어온다. 요청 내용은 ReqSkill 패킷의 구조체를 그대로 쓴다.
		// 검사하고 결과를 ResSkill로 알린다. 승인이면 시전 시간이 없는 스킬은 바로 발동(발동 통지, 피해)하고,
		// 있는 스킬은 시전을 시작한다(NotiSkillCast). 시전은 OnUpdate가 끝나는 시각에 발동한다.
		// - false면 호출부가 연결을 끊는다: 잘못된 요청(소유 객체가 입장 대기 중, AutoTarget 목록의 개수 초과나 중복)이거나
		//   요청자에게 응답을 보내지 못했다.
		// - Target·AutoTarget과 NonTarget 즉발·지속 범위·투사체 스킬을 처리한다.
		[[nodiscard]]
		bool UseSkill(const Game::SReqSkill &request);
		// 맵 프레임의 스킬 갱신 단계(이동과 섹터 반영 다음)에서 부른다. 끝나는 시각이 지난 시전을 발동하고, 지속 범위와 투사체를 갱신한다.
		// tickSeconds는 투사체가 한 스텝 움직일 시간이다(플레이어 이동과 같은 프레임 간격).
		void OnUpdate(double tickSeconds);
		// 진행 중인 시전을 지운다. 발동하지 않고 재사용 대기는 돌려주지 않는다. 시전 중이 아니면 아무 일도 없다.
		// 시전을 끊는 경로는 이 함수 하나다. (지금은 맵을 떠날 때. 이후 기절 같은 효과)
		void CancelCast() noexcept;
		// 이 매니저가 만든 스킬 객체(지속 범위, 투사체)를 모두 맵에서 빼고(NotiDespawn) 버린다.
		// 피해 계산에 시전자가 필요하므로 시전자가 맵을 떠날 때 부른다. 소유 객체가 아직 맵에 있을 때 부른다.
		void RemoveSkillObjects();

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
								GameCoreLib::Math::SCoord2D origin);
		// 스킬의 대상 후보를 찾는다. 소유 객체에게 보이는 살아 있는 몬스터가 아니면 nullptr이다. 사거리와 범위는 보지 않는다.
		[[nodiscard]]
		Object::Monster::CMonster	*findTarget(NetEntityId targetId) const;
		// AutoTarget 요청의 목록에서 맞을 대상을 찾는다. 후보가 아니거나 범위 밖인 대상만 빼고 목록의 순서를 지킨다.
		// 범위는 origin(승인할 때 고정한 기준점)에 놓는다. checkSkill이 승인한 요청만 넘긴다(범위를 만들 수 있다).
		[[nodiscard]]
		std::vector<Object::Monster::CMonster *>	findAutoTargets(const GameData::Server::Skill::SSkillRow &skill,
													const Game::SReqSkill &request, GameCoreLib::Math::SCoord2D origin) const;
		// NonTarget 즉발 스킬의 대상을 찾는다. 범위를 origin(승인할 때 고정한 기준점)에 놓고, 소유 객체에게 보이는 살아 있는 몬스터 중
		// 몸이 범위에 걸치는 것을 순회 순서대로 MaxTargetCount까지 고른다. 상한을 넘으면 어느 대상이 맞는지는 정하지 않는다. 허용 오차는 쓰지 않는다.
		// checkSkill이 승인한 요청만 넘긴다(범위를 만들 수 있다).
		[[nodiscard]]
		std::vector<Object::Monster::CMonster *>	findAreaTargets(const GameData::Server::Skill::SSkillRow &skill,
													const Game::SReqSkill &request, GameCoreLib::Math::SCoord2D origin) const;
		// AutoTarget 목록이 MaxTargetCount 이하이고 같은 ID가 두 번 들어 있지 않다.
		[[nodiscard]]
		static bool 				isValidTargetIds(const GameData::Server::Skill::SSkillRow &skill,
								const std::vector<uint64> &targetIds) noexcept;
		// 지속 범위를 고정한 범위의 기준점에 놓는다(NotiSpawn, 시전자도 받는다). 피해는 놓은 뒤 updateAreaEffects의 틱이 준다.
		// 기준점이 맵 밖이면(맵 가장자리에서 조준점에 놓는 범위) 놓지 않는다. 빈 곳에 쓴 것과 같다.
		void 					enterAreaEffect(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
								GameCoreLib::Math::SCoord2D origin);
		// 지속 범위마다 끝났으면 맵에서 빼고, 아니면 겹침을 갱신한 뒤 틱 시각이 지났으면 피해를 준다.
		// 장판마다 겹침 갱신과 틱을 이어서 한다. 앞 장판이 죽인 몬스터는 뒤 장판의 겹침에서 빠진다.
		void 					updateAreaEffects();
		// 투사체를 시전자 위치(origin)에서 조준점 방향으로 쏜다(NotiSpawn, 시전자도 받는다). 목적지는 사거리 끝이고 맵 경계를 넘으면 경계에서 자른다.
		// checkSkill이 승인한 요청만 넘긴다(조준점이 origin과 달라 방향이 있다).
		void 					enterProjectile(const GameData::Server::Skill::SSkillRow &skill, const Game::SReqSkill &request,
								GameCoreLib::Math::SCoord2D origin);
		// 투사체마다 한 스텝 움직이고 섹터가 바뀌었으면 맵에 알린다. 지나간 구간에 새로 들어온 몬스터를 맞히고,
		// 관통 수를 다 썼거나 목적지에 닿은 투사체는 맵에서 뺀다.
		void 					updateProjectiles(double tickSeconds);
		// 투사체의 겹침에 새로 들어온 몬스터를 이번에 지나간 구간(segment)에서 몸이 먼저 닿은 순으로 남은 관통 수만큼 맞힌다(applyHits).
		// 트리거를 갱신한 바로 뒤에 부른다.
		void					hitEnteredTargets(Object::SkillObject::CProjectile &projectile, const GameCoreLib::Combat::SHitArea &segment);
		// 판정을 통과한 대상들에게 타수만큼 피해를 주고 알린다. 피해 통지는 맞은 대상의 위치를 보는 플레이어가 받고, 같은 섹터의 대상끼리 묶는다.
		// 체력이 0이 된 대상은 통지를 모두 보낸 뒤 죽이고 맵에서 뺀다.
		void 					applyHits(const GameData::Server::Skill::SSkillRow &skill, uint32 requestId,
								const std::vector<Object::Monster::CMonster *> &targets);

	private:
		// 진행 중인 시전이다. 발동할 때 필요한 값을 승인할 때 고정해 둔다.
		struct SCast
		{
			// 요청 내용(요청 번호, 스킬, 조준점, 대상)이다.
			Game::SReqSkill 							m_request;
			const GameData::Server::Skill::SSkillRow 	*m_pSkill;
			TimePoint 									m_endsAt;
			// 승인할 때의 시전자 서버 좌표다. 범위와 사거리의 기준점이다.
			GameCoreLib::Math::SCoord2D					m_origin;
		};

	private:
		Object::Character::CCharacter			&m_owner;
		// 스킬 ID별 다음 사용 가능 시각이다. 쓴 적 없는 스킬은 없다.
		std::unordered_map<uint32, TimePoint> 	m_readyAtBySkill;
		// 진행 중인 시전이다. 없으면 시전 중이 아니다.
		std::optional<SCast> 					m_cast;
		// 이 매니저가 만들어 맵에 놓은 지속 범위다. 맵(섹터)과 함께 갖는다. 끝나거나 시전자가 맵을 떠나면 뺀다.
		std::vector<CAreaEffectPtr> 			m_areaEffects;
		// 이 매니저가 쏜 투사체다. 맵(섹터)과 함께 갖는다. 목적지에 닿거나 시전자가 맵을 떠나면 뺀다.
		std::vector<CProjectilePtr> 			m_projectiles;
	};
}
