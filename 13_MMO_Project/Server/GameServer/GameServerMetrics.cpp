#include "pch.h"
#include "MetricsSnapshot.h"
#include "GameDataEnums.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketDispatch.g.h"
#include "CMapManager.h"
#include "GameServerMetrics.h"

namespace GameServer
{
	namespace
	{
		using namespace GameServerMetricsDetail;

		// 지표 라벨 이름. 없는 타입은 nullptr이다.
		const char *getObjectTypeName(GameData::EObjectType objectType) noexcept
		{
			switch (objectType)
			{
			case GameData::EObjectType::Character:
				return "character";
			case GameData::EObjectType::Monster:
				return "monster";
			case GameData::EObjectType::AreaEffect:
				return "area_effect";
			case GameData::EObjectType::Projectile:
				return "projectile";
			default:
				return nullptr;
			}
		}

		void appendPacketCounter(const char *pName, const char *pPacketName, const char *pResult, uint64 value,
			MetricsLib::SMetricsSnapshot &outMetrics)
		{
			if (value == 0)
			{
				return;
			}
			std::vector<MetricsLib::SMetricLabel> labels{{"packet", pPacketName}};
			if (pResult != nullptr)
			{
				labels.push_back({"result", pResult});
			}
			outMetrics.m_counters.push_back({pName, value, std::move(labels)});
		}
	}

	void CGameServerMetrics::Collect(const CMapManager &mapManager, MetricsLib::SMetricsSnapshot &outMetrics) const
	{
		// 오브젝트: Grafana에서 생성 - 소멸로 타입별 현재 수를 본다.
		for (size_t index = 0; index < kObjectTypeCount; ++index)
		{
			const char *pTypeName = getObjectTypeName(static_cast<GameData::EObjectType>(index));
			if (pTypeName == nullptr)
			{
				continue;
			}
			outMetrics.m_counters.push_back({"game_objects_created_total", g_createdObjects[index].load(std::memory_order_relaxed),
				{{"type", pTypeName}}});
			outMetrics.m_counters.push_back({"game_objects_destroyed_total",
				g_destroyedObjects[index].load(std::memory_order_relaxed), {{"type", pTypeName}}});
		}

		// 맵 인원: 템플릿 ID별 인스턴스 합계와 인스턴스 최대. 입장 예약·로딩 중인 자리도 포함한다.
		std::map<uint32, std::pair<uint64, uint32>> playersByMapId;
		mapManager.CollectPlayerCounts(playersByMapId);
		for (const auto &[mapId, players] : playersByMapId)
		{
			const std::string mapIdText = std::to_string(mapId);
			outMetrics.m_gauges.push_back({"game_map_players", static_cast<double>(players.first), {{"map_id", mapIdText}}});
			outMetrics.m_gauges.push_back({"game_map_instance_players_max", static_cast<double>(players.second),
				{{"map_id", mapIdText}}});
		}

		// 패킷: 생성 dispatch와 송신 함수가 센 값. 0인 조합은 내보내지 않는다.
		const Game::SPacketCounters *pCounters = Game::g_pPacketCounters;
		if (pCounters == nullptr)
		{
			return;
		}
		for (uint16 opcode = 1; opcode <= Game::kMaxPacketType; ++opcode)
		{
			const char *pPacketName = Game::ToString(static_cast<Game::EPacketType>(opcode));
			if (pPacketName == nullptr)
			{
				continue;
			}
			const auto load = [](const std::atomic<uint64> &counter)
				{
					return counter.load(std::memory_order_relaxed);
				};
			appendPacketCounter("game_packets_received_total", pPacketName, "handled", load(pCounters->m_handled[opcode]), outMetrics);
			appendPacketCounter("game_packets_received_total", pPacketName, "rejected", load(pCounters->m_rejected[opcode]), outMetrics);
			appendPacketCounter("game_packets_received_total", pPacketName, "malformed", load(pCounters->m_malformed[opcode]),
				outMetrics);
			appendPacketCounter("game_packets_sent_total", pPacketName, nullptr, load(pCounters->m_sent[opcode]), outMetrics);
		}
		outMetrics.m_counters.push_back({"game_packets_invalid_opcode_total",
			pCounters->m_invalidOpcode.load(std::memory_order_relaxed), {}});
	}
}
