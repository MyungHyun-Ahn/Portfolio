#pragma once

namespace MetricsLib
{
	struct SMetricsSnapshot;
}

namespace GameServer
{
	class CMapManager;

	// 기록 함수는 어느 스레드에서 불러도 된다. 누계를 relaxed로 늘린다.
	// 오브젝트를 기록하는 소스(CObject.cpp)가 다른 시험 프로젝트에도 들어가므로 기록 쪽은 헤더에 둔다.
	// 사용하는 소스는 GameDataEnums.h를 먼저 포함한다.
	namespace GameServerMetricsDetail
	{
		// End는 게임 데이터 생성기가 붙이는 값(가장 큰 값 + 1)이다. 오브젝트 타입이 늘면 GameServerMetrics.cpp의 라벨 이름만 늘린다.
		inline constexpr size_t kObjectTypeCount = static_cast<size_t>(GameData::EObjectType::End);

		inline std::array<std::atomic<uint64>, kObjectTypeCount> 	g_createdObjects{};
		inline std::array<std::atomic<uint64>, kObjectTypeCount> 	g_destroyedObjects{};

		// 표에 없는 타입은 표를 함께 고치지 않은 호출자 버그로 보고 멈춘다.
		inline size_t GetObjectTypeIndex(GameData::EObjectType objectType) noexcept
		{
			const auto index = static_cast<size_t>(objectType);
			if (index >= kObjectTypeCount)
			{
				__debugbreak();
			}
			return index;
		}
	}

	inline void RecordObjectCreated(GameData::EObjectType objectType) noexcept
	{
		using namespace GameServerMetricsDetail;
		g_createdObjects[GetObjectTypeIndex(objectType)].fetch_add(1, std::memory_order_relaxed);
	}

	inline void RecordObjectDestroyed(GameData::EObjectType objectType) noexcept
	{
		using namespace GameServerMetricsDetail;
		g_destroyedObjects[GetObjectTypeIndex(objectType)].fetch_add(1, std::memory_order_relaxed);
	}

	class CGameServerMetrics
	{
	public:
		// 로그 스레드에서 누계, 맵 인원, 패킷 수를 읽어 지표에 더한다. 맵 목록은 CMapManager의 읽기 락으로 훑는다.
		void Collect(const CMapManager &mapManager, MetricsLib::SMetricsSnapshot &outMetrics) const;
	};
}
