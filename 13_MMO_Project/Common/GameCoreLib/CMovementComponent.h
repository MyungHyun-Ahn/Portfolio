#pragma once

namespace GameCoreLib
{
	class CMovementComponent
	{
	public:
		// 이동 후의 목적지 좌표를 반환한다.
		[[nodiscard]]
		std::optional<SCoord2D> Update(SCoord2D current, double speedCmPerSecond, double tickSeconds) const noexcept;

		[[nodiscard]]
		bool IsAtDestination(SCoord2D position) const noexcept;
		
		// 이동 중이면 목적지를, 멈춰 있으면 빈 값을 반환한다.
		[[nodiscard]]
		std::optional<SCoord2D> GetDestination() const noexcept;
		void SetDestination(SCoord2D destination) noexcept;
		void ClearDestination() noexcept;

		// 좌표를 확정한 후 호출한다.
		// - 목적지에 도달하면 목적지를 초기화한다.
		void OnPositionCommitted(SCoord2D committedPosition) noexcept;

	private:
		std::optional<SCoord2D> m_destination;
	};
}
