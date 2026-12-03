#pragma once

namespace Game
{
	enum class EMovementStep
	{
		Idle,
		Moving,
		Arrived
	};

	// 좌표와 시간은 각각 cm와 초다. Step 한 번이 고정 틱 하나이며 렌더 프레임과 무관하다.
	class CClientMovement
	{
	public:
		CClientMovement(GameCoreLib::SCoord2D start, double speedCmPerSecond, double tickSeconds) noexcept;
		void SetDestination(GameCoreLib::SCoord2D destination) noexcept;
		void StopAt(GameCoreLib::SCoord2D position) noexcept
		{
			m_position = position;
			m_movement.ClearDestination();
		}
		[[nodiscard]]
		std::optional<GameCoreLib::SCoord2D> GetDestination() const noexcept
		{
			return m_movement.GetDestination();
		}
		[[nodiscard]]
		EMovementStep Step() noexcept;
		[[nodiscard]]
		GameCoreLib::SCoord2D GetPosition() const noexcept
		{
			return m_position;
		}

	private:
		GameCoreLib::CMovementComponent m_movement;
		GameCoreLib::SCoord2D m_position;
		const double m_speedCmPerSecond;
		const double m_tickSeconds;
	};
}
