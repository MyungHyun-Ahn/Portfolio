#pragma once

namespace GameServer
{
	// 한 배치 자리에서 고정 구성의 몬스터를 내고, 사라지면 리스폰 시간 뒤에 다시 낸다.
	// 클라이언트에 보이지 않는 서버 내부 객체라 CObject가 아니다. 언제 무엇을 어디에 낼지 정해 몬스터를 만들고,
	// 섹터 등록과 주변 통지는 맵에 맡긴다(CMap::EnterObject). 스포너를 소유한 맵의 워커에서만 호출한다.
	class CSpawner
	{
	public:
		using TimePoint = std::chrono::steady_clock::time_point;

		// monsterIds는 구성을 펼친 목록이다. (하이에나 3 + 우두머리 1이면 원소 4개)
		// 구성의 모든 자리를 "나올 시각 = now"로 큐에 넣는다. 처음 스폰도 리스폰과 같은 경로를 탄다.
		CSpawner(uint32 placementId, GameCoreLib::SCoord2D center, uint32 radiusCm, uint32 respawnSeconds,
			const std::vector<uint32> &monsterIds, TimePoint now);

		[[nodiscard]]
		uint32 					GetPlacementId() const noexcept;
		[[nodiscard]]
		GameCoreLib::SCoord2D 	GetCenter() const noexcept;
		[[nodiscard]]
		uint32 					GetRadiusCm() const noexcept;

		// 맵 프레임마다 부른다. 중심 섹터를 시야에 둔 플레이어가 있으면, 나올 시각이 지난 몬스터를 모두 만들어 map에 넣는다.
		// 판정은 중심 섹터 하나만 본다. 비활성인 동안에도 큐의 시각은 흐르므로, 다시 활성이 된 틱에 밀린 몬스터가 한꺼번에 나온다.
		void 					Update(TimePoint now, CMap &map);
		// now + 리스폰 시간에 monsterId가 다시 나오도록 큐 뒤에 넣는다. 이 스포너가 낸 몬스터의 죽음 처리에서 부른다.
		void 					EnqueueRespawn(uint32 monsterId, TimePoint now);

	private:
		// 반경 안의 정수 cm 좌표를 고르게 하나 뽑는다. 반경이 0이면 중심이다.
		// 좌표가 패킷에 싣는 정수 cm와 그대로 같다. 범위가 맵 안에 들어가는 것은 테이블 검증이 확인한다.
		[[nodiscard]]
		GameCoreLib::SCoord2D 	pickSpawnPosition() const;

	private:
		const uint32 								m_placementId;
		const GameCoreLib::SCoord2D 				m_center;
		const uint32 								m_radiusCm;
		const std::chrono::seconds 					m_respawnInterval;
		// (나올 시각, MonsterId). 리스폰 시간이 스포너에 하나라 먼저 사라진 몬스터가 먼저 나온다. 맨 앞만 보면 된다.
		std::deque<std::pair<TimePoint, uint32>> 	m_respawnQueue;
	};
}
