#pragma once

namespace GameCoreLib::Movement
{
	// 좌표를 목적지로 한 스텝씩 옮긴다. 목적지 앞에 거쳐 갈 점을 둘 수 있다.
	class CMovementComponent
	{
	public:
		// 이동 후의 좌표를 반환한다. 거쳐 갈 점에 닿으면 그 점을 지우고, 남은 거리만큼 다음 점으로 이어 간다.
		[[nodiscard]]
		std::optional<Geometry::SCoord2D> Update(Geometry::SCoord2D current, double speedCmPerSecond, double tickSeconds) noexcept;

		// 거쳐 갈 점이 남아 있으면 목적지와 같은 좌표에 있어도 도착이 아니다.
		[[nodiscard]]
		bool IsAtDestination(Geometry::SCoord2D position) const noexcept;
		
		// 이동 중이면 목적지를, 멈춰 있으면 빈 값을 반환한다. 거쳐 갈 점이 남아 있어도 마지막 목적지다.
		[[nodiscard]]
		std::optional<Geometry::SCoord2D> GetDestination() const noexcept;
		// 거쳐 갈 점들과 목적지를 지나는 순서로 담는다. 멈춰 있으면 비어 있다.
		[[nodiscard]]
		const std::vector<Geometry::SCoord2D>& GetPath() const noexcept;
		// 거쳐 갈 점을 버리고 목적지로 곧장 간다.
		void 		SetDestination(Geometry::SCoord2D destination) noexcept;
		// via를 거쳐 새 목적지로 간다. via는 지금 목적지로 가던 길에서 방향을 바꾼 자리라 지금 목적지를 대신한다.
		// 아직 지나지 않은 점은 그대로 둔다. 버리면 모서리를 가로지른다.
		// 길이가 0인 구간은 넣지 않는다. current에서 갈 곳이 남지 않으면 멈춘다.
		void 		SetDestinationVia(Geometry::SCoord2D current, Geometry::SCoord2D via, Geometry::SCoord2D destination) noexcept;
		// 지금 목적지로 가는 마지막 구간의 시작점이다. 거쳐 갈 점이 없으면 current다. via는 이 구간 위에 있다.
		[[nodiscard]]
		Geometry::SCoord2D GetLastSegmentStart(Geometry::SCoord2D current) const noexcept;
		// via가 앞으로 지나갈 자리인지 본다. 이미 지나쳤거나 멈춰 있으면 false다.
		[[nodiscard]]
		bool 		IsViaAhead(Geometry::SCoord2D current, Geometry::SCoord2D via) const noexcept;
		// SetDestinationVia(current, via, ...)를 부르면 current에서 via까지 걸어갈 거리다. 아직 지나지 않은 점을 거쳐서 잰다.
		[[nodiscard]]
		double 		GetDistanceToVia(Geometry::SCoord2D current, Geometry::SCoord2D via) const noexcept;
		void 		ClearDestination() noexcept;

		// 좌표를 확정한 후 호출한다.
		// - 목적지에 도달하면 목적지를 초기화한다.
		void OnPositionCommitted(Geometry::SCoord2D committedPosition) noexcept;

	private:
		std::vector<Geometry::SCoord2D> 	m_path;	// 아직 지나지 않은 점들과 마지막 목적지
	};
}
