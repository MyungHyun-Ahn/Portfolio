#pragma once

namespace GameClientLib
{
	enum class EMovementStep
	{
		Idle,
		Moving,
		ReachedCorner,	// 꺾이는 점에 닿았다. GetDestination()이 다음 구간의 목적지다. CSelfMovement::Step만 돌려준다.
		Interrupted,	// 꺾이는 점에서 다음 구간을 요청하지 못해 멈췄다. GameClient::StepSelfMovement만 돌려준다.
		Arrived			// 최종 목적지에 닿았다.
	};

	// 좌표와 시간은 각각 cm와 초다. 한 구간 안에서는 직선 등속 이동이라 Step의 경과 시간을 잘게 나눠도 같은 시각에는 같은 위치에 있다.
	// 그래서 서버 틱과 다른 간격(예: 렌더 프레임마다)으로 진행해도 된다.
	// 꺾이는 점에 닿은 스텝은 그 점에서 끝나고, 다음 구간은 다음 스텝부터 걷는다. 그래서 꺾일 때마다 최대 한 스텝만큼 늦어진다.
	class CSelfMovement
	{
	public:
		CSelfMovement(GameCoreLib::Geometry::SCoord2D start, double speedCmPerSecond) noexcept;
		// path는 CNavMesh::FindPath의 결과다. 꺾이는 점들과 최종 목적지를 차례로 지난다. 비어 있으면 안 된다.
		void SetPath(std::vector<GameCoreLib::Geometry::SCoord2D> path) noexcept;
		void StopAt(GameCoreLib::Geometry::SCoord2D position) noexcept
		{
			m_position = position;
			m_path.clear();
			m_movement.ClearDestination();
		}
		// 좌표만 옮긴다. 걷는 중이면 그 자리에서 가던 길을 계속 간다.
		void SetPosition(GameCoreLib::Geometry::SCoord2D position) noexcept
		{
			m_position = position;
		}
		// 지금 걷는 구간의 목적지다.
		[[nodiscard]]
		std::optional<GameCoreLib::Geometry::SCoord2D> GetDestination() const noexcept
		{
			return m_movement.GetDestination();
		}
		// 지금 구간의 목적지부터 최종 목적지까지 남은 점들이다. 멈춰 있으면 비어 있다.
		[[nodiscard]]
		const std::vector<GameCoreLib::Geometry::SCoord2D>& GetPath() const noexcept
		{
			return m_path;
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
		std::vector<GameCoreLib::Geometry::SCoord2D> m_path;
		GameCoreLib::Geometry::SCoord2D m_position;
		const double m_speedCmPerSecond;
	};
}
