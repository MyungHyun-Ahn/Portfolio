#pragma once

namespace GameServer
{
	class CMonster final : public CObject
	{
	public:
		// pSpawner는 이 몬스터를 낸 스포너다. 스포너가 낸 몬스터가 아니면(이후 스킬 소환 등) nullptr이다.
		// 스포너는 맵이 소유하고 맵이 끝날 때까지 주소가 바뀌지 않는다. 몬스터는 같은 맵 안에서만 산다.
		// 몬스터가 머무는 홈 영역은 자기 스포너의 중심과 반경이다. 죽으면 이 스포너에 리스폰을 예약한다(전투 작업).
		CMonster(uint32 monsterId, GameCoreLib::SCoord2D position, CSpawner *pSpawner) noexcept;
		~CMonster() override;

		[[nodiscard]]
		uint32 		GetMonsterId() const noexcept;
		[[nodiscard]]
		CSpawner 	*GetSpawner() const noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

	private:
		// 지금은 움직이지 않는다. 이동 속도는 전투 작업의 스탯 설계에서 몬스터 데이터로 정한다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		const uint32 		m_monsterId;
		CSpawner *const 	m_pSpawner;
	};
}
