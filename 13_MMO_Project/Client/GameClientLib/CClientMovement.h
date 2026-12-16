#pragma once

namespace GameClientLib
{
	enum class EMovementStep
	{
		Idle,
		Moving,
		Arrived
	};

	// 좌표와 시간은 각각 cm와 초다. 직선 등속 이동이라 Step의 경과 시간을 잘게 나눠도 같은 시각에는 같은 위치에 있다.
	// 그래서 서버 틱과 다른 간격(예: 렌더 프레임마다)으로 진행해도 되며, 차이는 도착 시각이 한 스텝 안에서 갈리는 것뿐이다.
	class CClientMovement
	{
	public:
		CClientMovement(GameCoreLib::Geometry::SCoord2D start, double speedCmPerSecond) noexcept;
		void SetDestination(GameCoreLib::Geometry::SCoord2D destination) noexcept;
		void StopAt(GameCoreLib::Geometry::SCoord2D position) noexcept
		{
			m_position = position;
			m_movement.ClearDestination();
		}
		[[nodiscard]]
		std::optional<GameCoreLib::Geometry::SCoord2D> GetDestination() const noexcept
		{
			return m_movement.GetDestination();
		}
		[[nodiscard]]
		// deltaSeconds는 유한한 0 이상 값이어야 한다(호출자 계약). 음수면 목적지 반대로 간다.
		EMovementStep Step(double deltaSeconds) noexcept;
		[[nodiscard]]
		GameCoreLib::Geometry::SCoord2D GetPosition() const noexcept
		{
			return m_position;
		}

	private:
		GameCoreLib::Movement::CMovementComponent m_movement;
		GameCoreLib::Geometry::SCoord2D m_position;
		const double m_speedCmPerSecond;
	};
}
