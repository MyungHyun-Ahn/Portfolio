#pragma once

namespace GameCoreLib::Movement
{
	class CMovementComponent
	{
	public:
		// 이동 후의 목적지 좌표를 반환한다.
		[[nodiscard]]
		std::optional<Math::SCoord2D> Update(Math::SCoord2D current, double speedCmPerSecond, double tickSeconds) const noexcept;

		[[nodiscard]]
		bool IsAtDestination(Math::SCoord2D position) const noexcept;
		
		// 이동 중이면 목적지를, 멈춰 있으면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<Math::SCoord2D> GetDestination() const noexcept;
		void SetDestination(Math::SCoord2D destination) noexcept;
		void ClearDestination() noexcept;

		// 좌표를 확정한 후 호출한다.
		// - 목적지에 도달하면 목적지를 초기화한다.
		void OnPositionCommitted(Math::SCoord2D committedPosition) noexcept;

	private:
		std::optional<Math::SCoord2D> m_destination;
	};
}
