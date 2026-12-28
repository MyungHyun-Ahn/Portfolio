#include "GameCoreLibPch.h"
#include <algorithm>
#include <fstream>
#include <limits>

namespace GameCoreLib::Navigation
{
	namespace
	{
		constexpr std::int32_t kFileMagic = 0x56414E4D; // "MNAV"
		constexpr std::int32_t kFileVersion = 1;
		constexpr std::int32_t kCellSizeCm = 500;

		// 0 이상 1 이하의 분수다. 분모는 항상 양수다.
		// 분자와 분모는 (선분 길이 x 변 길이)를 넘지 않는다. 변은 내비메시 타일의 대각선(36 m)보다 짧으므로,
		// 두 분수를 비교하는 곱셈은 8 km 맵까지 int64를 넘지 않는다.
		struct SRatio
		{
			std::int64_t m_numerator{};
			std::int64_t m_denominator{1};

			bool operator<(const SRatio& other) const noexcept
			{
				return m_numerator * other.m_denominator < other.m_numerator * m_denominator;
			}
		};

		// 선분에서 폴리곤 하나에 덮인 구간이다. 선분의 시작이 0, 끝이 1이다.
		struct SCoveredRange
		{
			SRatio m_enter{0, 1};
			SRatio m_leave{1, 1};
		};

		[[nodiscard]]
		Geometry::SCoord2D findNearestInPolygon(const SNavPolygon& polygon, Geometry::SCoord2D point) noexcept
		{
			bool isInside = true;
			double nearestCm = std::numeric_limits<double>::infinity();
			Geometry::SCoord2D nearest{};
			Geometry::SCoord2D previous = Geometry::ToCoord2D(polygon.m_vertices.back());
			for (const Geometry::SIntCoord2D navVertex : polygon.m_vertices)
			{
				const Geometry::SCoord2D vertex = Geometry::ToCoord2D(navVertex);
				isInside = isInside && (vertex.m_xCm - previous.m_xCm) * (point.m_yCm - previous.m_yCm) >=
					(vertex.m_yCm - previous.m_yCm) * (point.m_xCm - previous.m_xCm);
				const Geometry::SCoord2D candidate = Geometry::FindNearestOnSegment(previous, vertex, point);
				const double distanceCm = Geometry::GetDistance(candidate, point);
				if (distanceCm < nearestCm)
				{
					nearestCm = distanceCm;
					nearest = candidate;
				}
				previous = vertex;
			}
			return isInside ? point : nearest;
		}

		// start에서 end까지의 선분이 폴리곤에 덮이는 구간을 구한다. 만나지 않으면 false다.
		[[nodiscard]]
		bool findCoveredRange(const SNavPolygon& polygon, Geometry::SIntCoord2D start, Geometry::SIntCoord2D end,
			SCoveredRange& outRange) noexcept
		{
			outRange = SCoveredRange{};
			Geometry::SIntCoord2D previous = polygon.m_vertices.back();
			for (const Geometry::SIntCoord2D vertex : polygon.m_vertices)
			{
				// 변의 왼쪽(0 이상)이 안이다. 선분을 따라가면 값이 startSide에서 endSide로 일정하게 변한다.
				const std::int64_t startSide = Geometry::GetSide(previous, vertex, start);
				const std::int64_t endSide = Geometry::GetSide(previous, vertex, end);
				previous = vertex;
				if (startSide < 0 && endSide < 0)
				{
					return false;
				}
				if (startSide < 0)
				{
					outRange.m_enter = std::max(outRange.m_enter, SRatio{-startSide, endSide - startSide});
				}
				else if (endSide < 0)
				{
					outRange.m_leave = std::min(outRange.m_leave, SRatio{startSide, startSide - endSide});
				}
			}
			return !(outRange.m_leave < outRange.m_enter);
		}

		// 링크들을 차례로 지나는 가장 짧은 길을 구한다(퍼널 알고리즘).
		// apex에서 보이는 범위의 왼쪽 끝과 오른쪽 끝을 링크마다 좁히다가, 두 끝이 엇갈리면 먼저 막은 쪽의 모서리에서 꺾는다.
		[[nodiscard]]
		std::vector<Geometry::SCoord2D> pullPath(Geometry::SIntCoord2D start, Geometry::SIntCoord2D end,
			const std::vector<const SNavLink*>& corridor)
		{
			std::vector<Geometry::SCoord2D> path;
			Geometry::SIntCoord2D apex = start;
			Geometry::SIntCoord2D left = start;
			Geometry::SIntCoord2D right = start;
			std::size_t leftIndex = 0;
			std::size_t rightIndex = 0;
			for (std::size_t index = 0; index <= corridor.size(); ++index)
			{
				// 폴리곤을 나가는 쪽에서 보면 변의 끝이 왼쪽, 시작이 오른쪽이다. 마지막에는 목적지로 좁힌다.
				const Geometry::SIntCoord2D nextLeft = index < corridor.size() ? corridor[index]->m_end : end;
				const Geometry::SIntCoord2D nextRight = index < corridor.size() ? corridor[index]->m_start : end;
				// 링크의 한쪽 끝이 apex면 이미 그 링크에 와 있는 것이다. 보이는 범위를 이 링크에서 새로 잡는다.
				if (nextLeft == apex || nextRight == apex)
				{
					left = nextLeft;
					right = nextRight;
					leftIndex = index;
					rightIndex = index;
					continue;
				}
				if (right == apex || Geometry::GetSide(apex, right, nextRight) >= 0)
				{
					if (left != apex && Geometry::GetSide(apex, left, nextRight) > 0)
					{
						path.push_back(Geometry::ToCoord2D(left));
						apex = left;
						right = left;
						index = leftIndex;
						continue;
					}
					right = nextRight;
					rightIndex = index;
				}
				if (left == apex || Geometry::GetSide(apex, left, nextLeft) <= 0)
				{
					if (right != apex && Geometry::GetSide(apex, right, nextLeft) < 0)
					{
						path.push_back(Geometry::ToCoord2D(right));
						apex = right;
						left = right;
						index = rightIndex;
						continue;
					}
					left = nextLeft;
					leftIndex = index;
				}
			}
			if (apex != end)
			{
				path.push_back(Geometry::ToCoord2D(end));
			}
			return path;
		}
	}

	bool CNavMesh::Load(const std::filesystem::path& path, std::uint32_t mapId)
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file)
		{
			return false;
		}
		const std::streamoff byteCount = file.tellg();
		if (byteCount <= 0 || byteCount % sizeof(std::int32_t) != 0)
		{
			return false;
		}
		std::vector<std::int32_t> values(static_cast<std::size_t>(byteCount) / sizeof(std::int32_t));
		file.seekg(0);
		if (!file.read(reinterpret_cast<char*>(values.data()), byteCount))
		{
			return false;
		}
		if (values.size() < 6 || values[0] != kFileMagic || values[1] != kFileVersion || static_cast<std::uint32_t>(values[2]) != mapId ||
			!readPolygons(values))
		{
			return false;
		}
		buildGrid();
		return true;
	}

	// 파일 형식은 MMOExportNavMeshCommandlet.h에 있다.
	bool CNavMesh::readPolygons(const std::vector<std::int32_t>& values)
	{
		const std::size_t vertexCount = static_cast<std::uint32_t>(values[3]);
		const std::size_t polygonCount = static_cast<std::uint32_t>(values[4]);
		const std::size_t linkCount = static_cast<std::uint32_t>(values[5]);
		const std::size_t vertexStart = 6;
		std::size_t position = vertexStart + vertexCount * 2;
		if (polygonCount == 0 || values.size() < position || values.size() - position < polygonCount * 2 + linkCount * 5)
		{
			return false;
		}

		m_polygons.assign(polygonCount, SNavPolygon{});
		std::size_t readLinkCount = 0;
		for (SNavPolygon& polygon : m_polygons)
		{
			// 폴리곤은 (정점 수, 정점 번호들, 이웃 수, 이웃들)이다. 읽기 전에 남은 길이를 확인한다.
			if (position >= values.size())
			{
				return false;
			}
			const std::size_t polygonVertexCount = static_cast<std::uint32_t>(values[position++]);
			if (polygonVertexCount < 3 || values.size() - position <= polygonVertexCount)
			{
				return false;
			}
			for (std::size_t index = 0; index < polygonVertexCount; ++index)
			{
				const std::size_t vertex = static_cast<std::uint32_t>(values[position++]);
				if (vertex >= vertexCount)
				{
					return false;
				}
				polygon.m_vertices.push_back(Geometry::SIntCoord2D{values[vertexStart + vertex * 2], values[vertexStart + vertex * 2 + 1]});
			}
			const std::size_t polygonLinkCount = static_cast<std::uint32_t>(values[position++]);
			if ((values.size() - position) / 5 < polygonLinkCount)
			{
				return false;
			}
			for (std::size_t index = 0; index < polygonLinkCount; ++index)
			{
				if (static_cast<std::uint32_t>(values[position]) >= polygonCount)
				{
					return false;
				}
				polygon.m_links.push_back(SNavLink{values[position], Geometry::SIntCoord2D{values[position + 1], values[position + 2]},
					Geometry::SIntCoord2D{values[position + 3], values[position + 4]}});
				position += 5;
			}
			readLinkCount += polygonLinkCount;
		}
		return position == values.size() && readLinkCount == linkCount;
	}

	void CNavMesh::buildGrid()
	{
		m_min = m_polygons.front().m_vertices.front();
		m_max = m_min;
		for (const SNavPolygon& polygon : m_polygons)
		{
			for (const Geometry::SIntCoord2D vertex : polygon.m_vertices)
			{
				m_min = Geometry::SIntCoord2D{std::min(m_min.m_xCm, vertex.m_xCm), std::min(m_min.m_yCm, vertex.m_yCm)};
				m_max = Geometry::SIntCoord2D{std::max(m_max.m_xCm, vertex.m_xCm), std::max(m_max.m_yCm, vertex.m_yCm)};
			}
		}
		m_columnCount = getColumn(m_max.m_xCm) + 1;
		m_rowCount = getRow(m_max.m_yCm) + 1;
		m_cells.assign(static_cast<std::size_t>(m_columnCount) * m_rowCount, {});

		for (std::size_t index = 0; index < m_polygons.size(); ++index)
		{
			// 칸의 경계에 닿은 폴리곤은 양쪽 칸에 모두 넣는다. 경계 위의 점은 한 칸만 보고도 찾을 수 있다.
			Geometry::SIntCoord2D min = m_polygons[index].m_vertices.front();
			Geometry::SIntCoord2D max = min;
			for (const Geometry::SIntCoord2D vertex : m_polygons[index].m_vertices)
			{
				min = Geometry::SIntCoord2D{std::min(min.m_xCm, vertex.m_xCm), std::min(min.m_yCm, vertex.m_yCm)};
				max = Geometry::SIntCoord2D{std::max(max.m_xCm, vertex.m_xCm), std::max(max.m_yCm, vertex.m_yCm)};
			}
			for (std::int32_t row = getRow(min.m_yCm); row <= getRow(max.m_yCm); ++row)
			{
				for (std::int32_t column = getColumn(min.m_xCm); column <= getColumn(max.m_xCm); ++column)
				{
					m_cells[static_cast<std::size_t>(row) * m_columnCount + column].push_back(static_cast<std::int32_t>(index));
				}
			}
		}
	}

	std::span<const std::int32_t> CNavMesh::getCell(Geometry::SIntCoord2D point) const noexcept
	{
		if (point.m_xCm < m_min.m_xCm || point.m_yCm < m_min.m_yCm || point.m_xCm > m_max.m_xCm || point.m_yCm > m_max.m_yCm)
		{
			return {};
		}
		return m_cells[static_cast<std::size_t>(getRow(point.m_yCm)) * m_columnCount + getColumn(point.m_xCm)];
	}

	std::int32_t CNavMesh::getColumn(double xCm) const noexcept
	{
		return static_cast<std::int32_t>(std::floor((xCm - m_min.m_xCm) / kCellSizeCm));
	}

	std::int32_t CNavMesh::getRow(double yCm) const noexcept
	{
		return static_cast<std::int32_t>(std::floor((yCm - m_min.m_yCm) / kCellSizeCm));
	}

	bool CNavMesh::IsWalkable(Geometry::SIntCoord2D point) const noexcept
	{
		for (const std::int32_t index : getCell(point))
		{
			if (m_polygons[index].Contains(point))
			{
				return true;
			}
		}
		return false;
	}

	Geometry::SCoord2D CNavMesh::findNearest(Geometry::SCoord2D point) const noexcept
	{
		// point가 있는 칸(격자 밖이면 가장 가까운 칸)에서 시작해 한 겹씩 넓힌다.
		const std::int32_t centerColumn = std::clamp(getColumn(point.m_xCm), 0, m_columnCount - 1);
		const std::int32_t centerRow = std::clamp(getRow(point.m_yCm), 0, m_rowCount - 1);
		double nearestCm = std::numeric_limits<double>::infinity();
		Geometry::SCoord2D nearest{};
		// ring번째 겹의 칸은 (ring - 1)칸 이상 떨어져 있으므로, 그보다 가까운 점을 찾았으면 끝낸다.
		// point가 맵에서 멀면 이 조건으로 끝나지 않으므로, 모든 칸을 본 뒤에도 끝낸다.
		const std::int32_t ringCount = std::max(m_columnCount, m_rowCount);
		for (std::int32_t ring = 0; ring < ringCount && nearestCm > static_cast<double>(ring - 1) * kCellSizeCm; ++ring)
		{
			for (std::int32_t row = std::max(0, centerRow - ring); row <= std::min(m_rowCount - 1, centerRow + ring); ++row)
			{
				for (std::int32_t column = std::max(0, centerColumn - ring); column <= std::min(m_columnCount - 1, centerColumn + ring);
					++column)
				{
					if (std::max(std::abs(row - centerRow), std::abs(column - centerColumn)) != ring)
					{
						continue;
					}
					for (const std::int32_t index : m_cells[static_cast<std::size_t>(row) * m_columnCount + column])
					{
						const Geometry::SCoord2D candidate = findNearestInPolygon(m_polygons[index], point);
						const double distanceCm = Geometry::GetDistance(candidate, point);
						if (distanceCm < nearestCm)
						{
							nearestCm = distanceCm;
							nearest = candidate;
						}
					}
				}
			}
		}
		return nearest;
	}

	Geometry::SCoord2D CNavMesh::ProjectPoint(Geometry::SCoord2D point) const
	{
		// 1. 갈 수 있는 좌표를 찍은 경우 바로 그 좌표를 향해 간다.
		const Geometry::SIntCoord2D rounded = Geometry::RoundToCm(point);
		if (IsWalkable(rounded))
		{
			return Geometry::ToCoord2D(rounded);
		}

		// 2. 가장 가까운 땅 둘레의 정수 점을 한 겹씩 넓히며 찾는다. 폴리곤의 정점이 정수라 반드시 찾는다.
		const Geometry::SCoord2D nearest = findNearest(point);
		const Geometry::SIntCoord2D center = Geometry::RoundToCm(nearest);
		double bestCm = std::numeric_limits<double>::infinity();
		Geometry::SIntCoord2D best{};
		// 3중 for 문이지만 도는 횟수는 적다. -> 많아야 10개 정도
		// ring번째 겹의 점은 nearest에서 (ring - 0.5) cm 이상 떨어져 있다.
		for (std::int32_t ring = 0; bestCm > ring - 0.5; ++ring)
		{
			for (std::int32_t yCm = -ring; yCm <= ring; ++yCm)
			{
				for (std::int32_t xCm = -ring; xCm <= ring; ++xCm)
				{
					const Geometry::SIntCoord2D candidate{center.m_xCm + xCm, center.m_yCm + yCm};
					if (std::max(std::abs(xCm), std::abs(yCm)) != ring || !IsWalkable(candidate))
					{
						continue;
					}

					const double distanceCm = Geometry::GetDistance(Geometry::ToCoord2D(candidate), nearest);
					if (distanceCm < bestCm)
					{
						bestCm = distanceCm;
						best = candidate;
					}
				}
			}
		}

		return Geometry::ToCoord2D(best);
	}

	bool CNavMesh::Raycast(Geometry::SCoord2D start, Geometry::SCoord2D end) const
	{
		const Geometry::SIntCoord2D from = Geometry::RoundToCm(start);
		const Geometry::SIntCoord2D to = Geometry::RoundToCm(end);
		if (!IsWalkable(from) || !IsWalkable(to))
		{
			return true;
		}

		return getWalkableRatio(from, to) < 1.0;
	}

	Geometry::SCoord2D CNavMesh::FindRaycastHit(Geometry::SCoord2D start, Geometry::SCoord2D end) const
	{
		const Geometry::SIntCoord2D from = Geometry::RoundToCm(ProjectPoint(start));
		return Geometry::Lerp(start, end, getWalkableRatio(from, Geometry::RoundToCm(end)));
	}

	double CNavMesh::getWalkableRatio(Geometry::SIntCoord2D from, Geometry::SIntCoord2D to) const
	{
		// 1. 선분이 지나는 칸의 폴리곤마다 선분을 덮는 구간을 구한다. 열마다 선분이 지나는 y 범위의 칸만 본다.
		//    to가 땅 밖이면 선분이 격자를 벗어날 수 있으므로 격자 안의 칸만 본다.
		std::vector<SCoveredRange> ranges;
		const double minXCm = std::min(from.m_xCm, to.m_xCm);
		const double maxXCm = std::max(from.m_xCm, to.m_xCm);
		const double minYCm = std::min(from.m_yCm, to.m_yCm);
		const double maxYCm = std::max(from.m_yCm, to.m_yCm);
		const double slope = from.m_xCm == to.m_xCm ? 0.0 :
			(static_cast<double>(to.m_yCm) - from.m_yCm) / (static_cast<double>(to.m_xCm) - from.m_xCm);
		const std::int32_t lastColumn = std::min(getColumn(maxXCm), m_columnCount - 1);
		for (std::int32_t column = std::max(getColumn(minXCm), 0); column <= lastColumn; ++column)
		{
			double lowYCm = minYCm;
			double highYCm = maxYCm;
			if (from.m_xCm != to.m_xCm)
			{
				const double columnXCm = m_min.m_xCm + static_cast<double>(column) * kCellSizeCm;
				const double enterYCm = from.m_yCm + (std::max(minXCm, columnXCm) - from.m_xCm) * slope;
				const double leaveYCm = from.m_yCm + (std::min(maxXCm, columnXCm + kCellSizeCm) - from.m_xCm) * slope;
				// 실수로 계산한 범위라 1 cm 넓혀 칸을 빠뜨리지 않는다.
				lowYCm = std::max(minYCm, std::min(enterYCm, leaveYCm) - 1.0);
				highYCm = std::min(maxYCm, std::max(enterYCm, leaveYCm) + 1.0);
			}

			const std::int32_t lastRow = std::min(getRow(highYCm), m_rowCount - 1);
			for (std::int32_t row = std::max(getRow(lowYCm), 0); row <= lastRow; ++row)
			{
				for (const std::int32_t index : m_cells[static_cast<std::size_t>(row) * m_columnCount + column])
				{
					SCoveredRange range;
					if (findCoveredRange(m_polygons[index], from, to, range))
					{
						ranges.push_back(range);
					}
				}
			}
		}

		// 2. 앞에서부터 구간들을 이어 붙이다가 빈틈이 나오면 거기서 막힌 것이다.
		std::sort(ranges.begin(), ranges.end(), [](const SCoveredRange& left, const SCoveredRange& right)
			{
				return left.m_enter < right.m_enter;
			});

		SRatio covered{0, 1};
		for (const SCoveredRange& range : ranges)
		{
			if (covered < range.m_enter)
			{
				break;
			}

			covered = std::max(covered, range.m_leave);
		}

		return static_cast<double>(covered.m_numerator) / static_cast<double>(covered.m_denominator);
	}

	bool CNavMesh::CanWalkStraight(Geometry::SCoord2D start, Geometry::SCoord2D end) const
	{
		// 1. 막히지 않았으면 바로 끝난다. 대부분 여기서 끝난다.
		if (!Raycast(ProjectPoint(start), end))
		{
			return true;
		}

		if (!IsWalkable(Geometry::RoundToCm(end)))
		{
			return false;
		}

		// 2. 막혔으면 직선이 땅에서 얼마나 벗어나는지 1 cm보다 촘촘하게 잰다. 점 사이에서는 0.5 cm까지 더 벗어날 수 있다.
		const std::int32_t stepCount = static_cast<std::int32_t>(Geometry::GetDistance(start, end)) + 1;
		for (std::int32_t step = 0; step < stepCount; ++step)
		{
			const Geometry::SCoord2D point = Geometry::Lerp(start, end, static_cast<double>(step) / stepCount);
			if (Geometry::GetDistance(point, findNearest(point)) > kMaxProjectionCm)
			{
				return false;
			}
		}
		return true;
	}

	std::vector<Geometry::SCoord2D> CNavMesh::FindPath(Geometry::SCoord2D start, Geometry::SCoord2D end) const
	{
		const Geometry::SIntCoord2D from = Geometry::RoundToCm(start);
		const Geometry::SIntCoord2D to = Geometry::RoundToCm(end);
		if (!Raycast(start, end))
		{
			return {Geometry::ToCoord2D(to)};
		}
		// 직선이 막혔으므로 두 점은 한 폴리곤에 있지 않다. 길이 있으면 링크를 하나 이상 지난다.
		const std::vector<const SNavLink*> corridor = CAStar(m_polygons).FindCorridor(getCell(from), from, to);
		if (corridor.empty())
		{
			return {};
		}
		return pullPath(from, to, corridor);
	}
}
