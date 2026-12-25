#pragma once

namespace GameServer::Map::Sector
{
	class CSectorGrid
	{
	public:
		// 테이블과 서버 설정에서 검증한 값으로만 생성한다. map은 이 격자를 가진 맵이고, 섹터의 통지 목록이 보낼 때 쓴다.
		CSectorGrid(CMap &map, const GameData::Server::World::SMapSectorLayout &layout, uint32 viewRadius);

		[[nodiscard]]
		std::optional<SSectorCell> FindCell(GameCoreLib::Geometry::SCoord2D position) const noexcept
		{
			if (!(m_layout.m_minX <= position.m_xCm && position.m_xCm <= m_layout.m_maxX &&
				m_layout.m_minY <= position.m_yCm && position.m_yCm <= m_layout.m_maxY))
			{
				return std::nullopt;
			}

			return SSectorCell{getSectorX(position.m_xCm), getSectorY(position.m_yCm)};
		}

		// 좌표가 속한 섹터에 객체를 등록한다. 플레이어면 조회 범위의 섹터를 활성으로 센다. 맵 밖 좌표면 등록하지 않고 false를 반환한다.
		[[nodiscard]]
		bool EnterObject(const CObjectPtr &spObject, GameCoreLib::Geometry::SCoord2D position);
		// 등록된 객체를 섹터에서 제거하고 그 객체가 있던 섹터를 반환한다. 등록되지 않은 ID면 빈 값을 반환한다.
		// 인계 뒤에도 호출할 수 있도록 객체에서는 생성 때 고정된 값(객체 종류)만 읽는다.
		// 인계 뒤에는 객체의 좌표를 읽을 수 없으므로, 주변에 퇴장을 알릴 때는 여기서 받은 섹터를 쓴다.
		[[nodiscard]]
		std::optional<SSectorCell> LeaveObject(NetEntityId netEntityId);
		// 등록된 객체를 ID로 찾는다. 등록되지 않은 ID면 nullptr이다.
		[[nodiscard]]
		Object::CObject *FindObject(NetEntityId netEntityId) const;

		// viewer 위치에서 target 위치가 보이는지(target의 섹터가 viewer 섹터의 조회 범위 안인지) 본다. 격자 밖의 좌표는 보이지 않는다.
		[[nodiscard]]
		bool IsInView(GameCoreLib::Geometry::SCoord2D viewer, GameCoreLib::Geometry::SCoord2D target) const noexcept;

		// 등록된 객체를 newCell로 옮긴다. 플레이어면 조회자 수를 이전 범위에서 빼고 새 범위에 더한다.
		// 등록되지 않은 ID는 호출자 버그라 검사하지 않는다. newCell은 이 격자의 FindCell()이 돌려준 유효한 섹터이고 지금 섹터와 달라야 한다.
		void MoveObject(NetEntityId netEntityId, SSectorCell newCell);

		[[nodiscard]]
		const CSector &GetSector(SSectorCell cell) const noexcept;
		// 섹터가 가진 통지 목록이다(CSector::GetListPacketManager). cell은 이 격자의 FindCell()이 돌려준 유효한 섹터여야 한다.
		[[nodiscard]]
		CListPacketManager &GetListPacketManager(SSectorCell cell) noexcept;
		// 모든 섹터에 모인 이동 시작 통지를 보낸다(CListPacketManager::FlushMoveStart).
		void FlushMoveStart();

		// 중심 섹터에서 조회 반경 안에 있는 섹터들을 돌며 등록된 객체마다 visit을 부른다. 맵 가장자리에서는 유효한 섹터 번호로 자른다.
		// 중심 섹터의 객체도 포함한다. visit이 false를 돌려주면 그 자리에서 멈춘다. visit 안에서 이 격자에 객체를 등록하거나 제거하면 안 된다.
		// center는 이 격자의 FindCell()이 돌려준 유효한 섹터여야 한다. 격자 밖의 번호는 검사하지 않는다.
		void ForEachObjectInView(SSectorCell center, const ObjectVisitor &visit) const;
		// min~max 사각형(양 끝 포함)이 닿는 섹터들을 돌며 등록된 객체마다 visit을 부른다. 맵 밖으로 나간 부분은 자른다.
		// 사각형이 맵과 겹치지 않으면 아무것도 부르지 않는다. visit의 조건은 위와 같다.
		void ForEachObjectInBounds(GameCoreLib::Geometry::SCoord2D min, GameCoreLib::Geometry::SCoord2D max,
			const ObjectVisitor &visit) const;
		// 같은 범위의 섹터들을 돌며 등록된 플레이어마다 visit을 부른다. 패킷을 받을 대상을 모을 때 쓴다. center의 조건은 위와 같다.
		void ForEachPlayerInView(SSectorCell center, const PlayerVisitor &visit) const;
		// 두 섹터의 범위 차이를 구한다.
		// 인자 순서를 바꾸면 새로 보이게 된 섹터와 더 이상 보이지 않는 섹터를 구한다. 두 인자의 조건은 center와 같고 visit은 위와 같다.
		void ForEachObjectInViewExcept(SSectorCell center, SSectorCell exceptCenter, const ObjectVisitor &visit) const;
		// 같은 범위 차이의 섹터들을 돌며 등록된 플레이어마다 visit을 부른다. 객체의 섹터 이동 통지를 받을 대상을 모을 때 쓴다.
		void ForEachPlayerInViewExcept(SSectorCell center, SSectorCell exceptCenter, const PlayerVisitor &visit) const;
		// 활성 섹터(조회 범위에 둔 플레이어가 있는 섹터)를 모두 돌며 등록된 객체마다 visit을 부른다. 프레임마다 갱신할 객체를 모을 때 쓴다.
		// 모은 객체를 고칠 수 있도록 const가 아닌 객체를 넘긴다. visit 안에서는 모으기만 하고, 고치는 것은 다 돈 뒤에 한다.
		// 객체가 움직여 섹터를 옮기면 돌고 있는 목록이 바뀐다.
		void ForEachActiveObject(const ActiveObjectVisitor &visit) const;

	private:
		// 좌표로 섹터의 인덱스를 찾는 함수
		[[nodiscard]]
		uint32 getSectorX(double xCm) const noexcept
		{
			return getSectorIndex(xCm, m_layout.m_minX, m_layout.m_columns);
		}

		[[nodiscard]]
		uint32 getSectorY(double yCm) const noexcept
		{
			return getSectorIndex(yCm, m_layout.m_minY, m_layout.m_rows);
		}

		[[nodiscard]]
		uint32 getSectorIndex(double cm, int32 origin, uint32 count) const noexcept
		{
			// 정수 경계 바로 아래의 좌표가 원점 차감 중 다음 셀로 반올림되지 않게 한다.
			const auto offset = static_cast<int64>(std::floor(cm)) - origin;
			return (std::min)(static_cast<uint32>(offset / m_layout.m_sectorSizeCm), count - 1);
		}

		// 한 축에서 조회 범위의 첫 섹터 번호와 마지막 섹터 번호를 구한다. 맵 가장자리에서는 유효한 번호로 자른다.
		[[nodiscard]]
		uint32 getViewMin(uint32 center) const noexcept
		{
			return center - (std::min)(center, m_viewRadius);
		}

		[[nodiscard]]
		uint32 getViewMax(uint32 center, uint32 count) const noexcept
		{
			return (std::min)(center + m_viewRadius, count - 1);
		}

		// 섹터 번호를 m_sectors의 위치로 바꾼다. 행 우선(Y행, X열) 배치다.
		[[nodiscard]]
		std::size_t getSectorSlot(SSectorCell cell) const noexcept
		{
			return static_cast<std::size_t>(cell.m_y) * m_layout.m_columns + cell.m_x;
		}

		[[nodiscard]]
		CSector &getSector(SSectorCell cell) noexcept;
		// center의 조회 범위에서 exceptCenter의 조회 범위를 뺀 섹터마다 visit을 부른다. visit이 false를 돌려주면 그 자리에서 멈춘다.
		void forEachSectorInViewExcept(SSectorCell center, SSectorCell exceptCenter,
			const SectorVisitor &visit) const;
		// 중심 섹터에서 조회 반경 안에 있는 섹터들의 조회자 수를 올리거나 내린다. 맵 가장자리에서는 유효한 섹터 번호로 자른다.
		void updateViewerCounts(SSectorCell center, bool isEntering) noexcept;

	private:
		GameData::Server::World::SMapSectorLayout 	m_layout;
		uint32 										m_viewRadius;
		SectorVec 									m_sectors;
		// 제거할 때 좌표를 다시 계산하지 않도록 객체가 현재 속한 섹터를 기억한다.
		EntityCellUMap 								m_cellsByEntity;
	};
}
