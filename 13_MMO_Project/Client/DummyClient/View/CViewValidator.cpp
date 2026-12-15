#include "pch.h"
#include <cmath>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "Interface/SDummyEvent.h"
#include "Interface/IDummyValidator.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Config/SReconnectConfig.h"
#include "View/SViewConfig.h"
#include "Config/SDummyClientConfig.h"
#include "View/SViewStats.h"
#include "CDummyClient.h"
#include "View/CViewValidator.h"

namespace DummyClient::View
{
	CViewValidator::CViewValidator(const Config::SDummyClientConfig &config, SViewStats &stats)
		: m_config(config)
		, m_stats(stats)
	{
	}

	void CViewValidator::OnEvent(CDummyClient &client, const Interface::SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case Interface::EDummyEvent::Step:
			m_stats.RecordVisible(m_visibleCounts);
			break;
		case Interface::EDummyEvent::ObservedSpawn:
			onSpawn(client, event.As<Interface::SObservedSpawnEvent>());
			break;
		case Interface::EDummyEvent::ObservedDespawn:
			onDespawn(event.As<Interface::SObservedDespawnEvent>());
			break;
		case Interface::EDummyEvent::ObservedClear:
			onClear();
			break;
		case Interface::EDummyEvent::ObservedCorrection:
			onCorrection(client, event.As<Interface::SObservedCorrectionEvent>());
			break;
		case Interface::EDummyEvent::ObservedInconsistency:
			onInconsistency(client, event.As<Interface::SObservedInconsistencyEvent>());
			break;
		default:
			break;
		}
	}

	void CViewValidator::onSpawn(CDummyClient &client, const Interface::SObservedSpawnEvent &event) noexcept
	{
		const std::uint64_t id = event.m_id;
		const auto &object = event.m_object;
		if (object.m_objectType != GameData::EObjectType::Character && object.m_objectType != GameData::EObjectType::Monster)
		{
			// 스킬 효과(지속 범위, 투사체)는 아직 집계하지 않는다. 보이는 목록에 없으므로 퇴장과 이동 통지도 세지 않는다.
			return;
		}
		// 이미 보이던 객체의 재입장은 일관성 오류로 따로 알려 오므로, 여기서는 이전 기록을 바꿔 끼워 두 번 세지 않는다.
		removeVisible(id);
		const auto owner = getOwner(object);
		++m_stats.m_spawns[owner];
		++m_visibleCounts[owner];
		m_visibleOwners.emplace(id, owner);
		if (owner == SViewStats::Monster)
		{
			// 몬스터는 닉네임이 없다. 닉네임 중복 검사는 캐릭터만 한다.
			return;
		}
		m_visibleNicknames.emplace(id, object.m_nickname);
		const std::uint32_t sameNicknameCount = ++m_visibleCountByNickname[object.m_nickname];
		// 자기 닉네임은 보이는 목록에 없으므로, 보인다면 이전 연결의 캐릭터가 남은 것이다.
		const std::uint32_t selfCount = object.m_nickname == client.GetLoginId() ? 1 : 0;
		if (sameNicknameCount + selfCount == 2)
		{
			++m_stats.m_duplicateNicknameVisible;
		}
	}

	void CViewValidator::onDespawn(const Interface::SObservedDespawnEvent &event) noexcept
	{
		const auto it = m_visibleOwners.find(event.m_id);
		if (it == m_visibleOwners.end())
		{
			// 보이지 않던 객체의 퇴장은 일관성 오류로 따로 알려 온다.
			return;
		}
		++m_stats.m_despawns[it->second];
		removeVisible(event.m_id);
	}

	void CViewValidator::onClear() noexcept
	{
		m_visibleOwners.clear();
		m_visibleNicknames.clear();
		m_visibleCountByNickname.clear();
		m_visibleCounts = {};
	}

	// 사람 캐릭터는 입력 방식이 달라 기준선을 흐리므로 화면 오차는 봇만 잰다(사람은 수신 수만 센다).
	void CViewValidator::onCorrection(CDummyClient &client, const Interface::SObservedCorrectionEvent &event) noexcept
	{
		const auto it = m_visibleOwners.find(event.m_id);
		if (it == m_visibleOwners.end())
		{
			return;
		}
		const auto owner = it->second;
		auto &counts = event.m_isStop ? m_stats.m_moveStops : m_stats.m_moveStarts;
		++counts[owner];
		if (!m_config.m_view.m_isObserverDriftChecked || owner != SViewStats::Bot)
		{
			return;
		}
		const double driftCm = std::hypot(event.m_notified.m_xCm - event.m_simulated.m_xCm,
			event.m_notified.m_yCm - event.m_simulated.m_yCm);
		m_stats.RecordDrift(driftCm);
		if (driftCm > m_config.m_view.m_observerDriftLimitCm)
		{
			++m_stats.m_driftExceeded;
			// 품질 실패다. 부하 시험은 세기만 하고 같은 부하를 유지한다.
			if (m_config.m_testMode == Config::ETestMode::Load)
			{
				return;
			}
			// 샘플의 error에 거리(cm, 올림), detail에 대상 객체 ID를 남긴다.
			client.Fail("observer_drift_exceeded", static_cast<DWORD>(std::ceil(driftCm)), event.m_id);
		}
	}

	// 사람 객체의 모순도 서버 시야 처리 오류이므로 똑같이 실패로 본다. 샘플에는 객체 ID를 남긴다.
	void CViewValidator::onInconsistency(CDummyClient &client, const Interface::SObservedInconsistencyEvent &event) noexcept
	{
		static constexpr std::array<const char *, 5> kReasons{"view_duplicate_spawn", "view_unknown_despawn", "view_unknown_move",
			"view_unknown_skill_caster", "view_unknown_skill_hit"};
		const auto index = static_cast<size_t>(event.m_kind);
		++m_stats.m_inconsistencies[index];
		client.Fail(kReasons[index], 0, event.m_id);
	}

	SViewStats::EOwner CViewValidator::getOwner(const GameClientLib::SObservedObject &object) const noexcept
	{
		if (object.m_objectType == GameData::EObjectType::Monster)
		{
			return SViewStats::Monster;
		}
		return object.m_nickname.starts_with(m_config.m_botPrefix) ? SViewStats::Bot : SViewStats::Human;
	}

	void CViewValidator::removeVisible(std::uint64_t id) noexcept
	{
		const auto ownerIt = m_visibleOwners.find(id);
		if (ownerIt == m_visibleOwners.end())
		{
			return;
		}
		--m_visibleCounts[ownerIt->second];
		m_visibleOwners.erase(ownerIt);
		const auto it = m_visibleNicknames.find(id);
		if (it == m_visibleNicknames.end())
		{
			return;
		}
		const auto countIt = m_visibleCountByNickname.find(it->second);
		if (--countIt->second == 0)
		{
			m_visibleCountByNickname.erase(countIt);
		}
		m_visibleNicknames.erase(it);
	}
}
