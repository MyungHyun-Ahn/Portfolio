#pragma once

namespace GameData::Server::Skill
{
	struct SSkillRow;
}

namespace GameServer::Object::SkillObject
{
	// 스킬이 맵에 남기는 객체(지속 범위, 투사체)의 공통 부모다.
	// 섹터에 등록되는 객체라 다른 객체처럼 NotiSpawn·NotiDespawn으로 나타나고 사라진다. 만든 시전자도 받는다.
	// 스킬 행, 시전자, 요청 번호와 겹침 감지(트리거)를 갖고, 프레임마다 할 일은 파생 타입의 UpdateSkill이 정한다.
	// 소유는 만든 시전자의 CSkillManager가 한다. 매니저는 종류를 모른 채 UpdateSkill을 부르고, Finished면 맵에서 빼고 버린다.
	// 맵 워커에서만 쓴다.
	class CSkillObject : public CObject, public Object::Component::ITriggerHandler
	{
	public:
		// 한 프레임 갱신의 결과다.
		enum class EUpdateResult
		{
			// 맵에 남는다.
			Continue,
			// 할 일이 끝났다. 매니저가 맵에서 빼고(NotiDespawn) 버린다.
			Finished
		};

		// 매니저의 스킬 갱신 단계에서 프레임마다 부른다. 이번 프레임의 일(이동, 겹침 갱신, 피해)을 하고 결과를 반환한다.
		// 피해는 manager.ApplyHits로 준다. 맵에서 빼는 것은 매니저가 한다(Finished를 반환한 뒤).
		// tickSeconds는 이번 프레임에 움직일 시간이다.
		[[nodiscard]]
		virtual EUpdateResult 						UpdateSkill(Skill::CSkillManager &manager, Map::CMap &map, double tickSeconds) = 0;

		// 겹침의 시작과 끝에는 기본으로 하는 일이 없다. 할 일이 있는 파생 타입만 재정의한다.
		void OnTriggerEnter(NetEntityId targetId) override;
		void OnTriggerExit(NetEntityId targetId) override;

	protected:
		// position은 객체의 처음 좌표다(지속 범위는 범위의 기준점, 투사체는 쏜 자리). targetType은 이 객체가 맞힐 종류다(시전자의 GetEnemyType).
		CSkillObject(GameData::EObjectType objectType, GameCoreLib::Geometry::SCoord2D position,
			const GameData::Server::Skill::SSkillRow &skill, GameData::EObjectType targetType, NetEntityId casterId, uint32 requestId);

		// 스폰 내용의 공통 필드와 시전자·스킬 칸을 채운다. 파생 타입의 MakeSpawnData()에서 호출한다.
		// 스킬 객체의 스폰 타입(S<종류>ObjectData)은 모두 m_casterId와 m_skillId를 갖는다.
		template<typename TData>
		void fillSkillSpawnData(TData &data) const noexcept
		{
			fillSpawnData(data);
			data.m_casterId = static_cast<uint64>(m_casterId);
			data.m_skillId = m_pSkill->GetSkillId();
		}

		// 겹침 목록의 ID를 맞을 대상으로 바꾼다. 앞에서부터 maxCount개까지다.
		// 방금 갱신한 겹침의 ID만 넘긴다. 이 프레임의 살아 있는 대상이라 모두 찾는다.
		[[nodiscard]]
		std::vector<Object::CUnit *> 	collectTargets(const Map::CMap &map, const NetEntityIdVec &targetIds, size_t maxCount) const;

	protected:
		// Skill 표의 행이다. 표는 서버가 떠 있는 동안 바뀌지 않는다.
		const GameData::Server::Skill::SSkillRow *const 	m_pSkill;
		// 이 객체를 만든 요청의 번호다. 이 객체가 준 피해의 통지에도 이 번호를 싣는다.
		const uint32 										m_requestId;
		// 겹침 감지다. 모양(SetArea)과 갱신(Update) 시점은 파생 타입이 정한다. 알림은 이 객체(ITriggerHandler)로 온다.
		Object::Component::CTriggerComponent				m_trigger;

	private:
		// 만든 시전자다. 스폰 통지에만 싣는다.
		const NetEntityId 									m_casterId;
	};
}
