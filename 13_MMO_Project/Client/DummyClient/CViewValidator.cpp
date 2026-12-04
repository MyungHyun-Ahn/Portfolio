#include "pch.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "SDummyEvent.h"
#include "IDummyValidator.h"
#include "SViewStats.h"
#include "CDummyClient.h"
#include "CViewValidator.h"

namespace Game
{
	CViewValidator::CViewValidator(const std::wstring &botPrefix, SViewStats &stats)
		: m_botPrefix(botPrefix)
		, m_stats(stats)
	{
	}

	void CViewValidator::OnEvent(CDummyClient &client, const SDummyEvent &event) noexcept
	{
		switch (event.m_type)
		{
		case EDummyEvent::Step:
			m_stats.RecordVisible(m_visibleCounts[SViewStats::Bot], m_visibleCounts[SViewStats::Human]);
			break;
		case EDummyEvent::ObservedSpawn:
			onSpawn(client, event.As<SObservedSpawnEvent>());
			break;
		case EDummyEvent::ObservedDespawn:
			onDespawn(event.As<SObservedDespawnEvent>());
			break;
		case EDummyEvent::ObservedClear:
			onClear();
			break;
		case EDummyEvent::ObservedCorrection:
			onCorrection(event.As<SObservedCorrectionEvent>());
			break;
		case EDummyEvent::ObservedInconsistency:
			onInconsistency(client, event.As<SObservedInconsistencyEvent>());
			break;
		default:
			break;
		}
	}

	void CViewValidator::onSpawn(CDummyClient &client, const SObservedSpawnEvent &event) noexcept
	{
		const std::uint64_t id = event.m_id;
		const auto &object = event.m_object;
		// 이미 보이던 객체의 재입장은 일관성 오류로 따로 알려 오므로, 여기서는 이전 기록을 바꿔 끼워 두 번 세지 않는다.
		removeVisible(id);
		const auto owner = getOwner(object.m_nickname);
		++m_stats.m_spawns[owner];
		++m_visibleCounts[owner];
		m_visibleNicknames.emplace(id, object.m_nickname);
		const std::uint32_t sameNicknameCount = ++m_visibleCountByNickname[object.m_nickname];
		// 자기 닉네임은 보이는 목록에 없으므로, 보인다면 이전 연결의 캐릭터가 남은 것이다.
		const std::uint32_t selfCount = object.m_nickname == client.GetLoginId() ? 1 : 0;
		if (sameNicknameCount + selfCount == 2)
		{
			++m_stats.m_duplicateNicknameVisible;
		}
	}

	void CViewValidator::onDespawn(const SObservedDespawnEvent &event) noexcept
	{
		const auto it = m_visibleNicknames.find(event.m_id);
		if (it == m_visibleNicknames.end())
		{
			// 보이지 않던 객체의 퇴장은 일관성 오류로 따로 알려 온다.
			return;
		}
		++m_stats.m_despawns[getOwner(it->second)];
		removeVisible(event.m_id);
	}

	void CViewValidator::onClear() noexcept
	{
		m_visibleNicknames.clear();
		m_visibleCountByNickname.clear();
		m_visibleCounts = {};
	}

	void CViewValidator::onCorrection(const SObservedCorrectionEvent &event) noexcept
	{
		const auto it = m_visibleNicknames.find(event.m_id);
		if (it == m_visibleNicknames.end())
		{
			return;
		}
		auto &counts = event.m_isStop ? m_stats.m_moveStops : m_stats.m_moveStarts;
		++counts[getOwner(it->second)];
	}

	// 사람 객체의 모순도 서버 시야 처리 오류이므로 똑같이 실패로 본다. 샘플에는 객체 ID를 남긴다.
	void CViewValidator::onInconsistency(CDummyClient &client, const SObservedInconsistencyEvent &event) noexcept
	{
		static constexpr std::array<const char *, 3> kReasons{"view_duplicate_spawn", "view_unknown_despawn", "view_unknown_move"};
		const auto index = static_cast<size_t>(event.m_kind);
		++m_stats.m_inconsistencies[index];
		client.Fail(kReasons[index], 0, event.m_id);
	}

	SViewStats::EOwner CViewValidator::getOwner(const std::wstring &nickname) const noexcept
	{
		return nickname.starts_with(m_botPrefix) ? SViewStats::Bot : SViewStats::Human;
	}

	void CViewValidator::removeVisible(std::uint64_t id) noexcept
	{
		const auto it = m_visibleNicknames.find(id);
		if (it == m_visibleNicknames.end())
		{
			return;
		}
		--m_visibleCounts[getOwner(it->second)];
		const auto countIt = m_visibleCountByNickname.find(it->second);
		if (--countIt->second == 0)
		{
			m_visibleCountByNickname.erase(countIt);
		}
		m_visibleNicknames.erase(it);
	}
}
