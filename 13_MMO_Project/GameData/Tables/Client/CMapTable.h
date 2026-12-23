#pragma once

#include "../Common/NavMeshFile.h"

namespace GameData::Client::World
{
	class CMapTable final : public CMapTableBase
	{
	public:
		// 맵의 걸을 수 있는 땅이다. 없는 맵이면 nullptr이다. 묶음을 내릴 때까지 유효하고 바뀌지 않는다.
		[[nodiscard]]
		static const GameCoreLib::Navigation::CNavMesh* FindNavMesh(std::uint32_t mapId) noexcept
		{
			const auto* pTable = static_cast<const CMapTable*>(GetCurrentTable());
			if (pTable == nullptr)
			{
				return nullptr;
			}
			const auto iter = pTable->m_navMeshes.find(mapId);
			return iter == pTable->m_navMeshes.end() ? nullptr : &iter->second;
		}

		// 맵마다 내비메시를 읽는다.
		[[nodiscard]]
		bool Init() override
		{
			m_navMeshes.clear();
			for (const auto& entry : GetRows())
			{
				if (!LoadNavMesh(CGameDataReader::GetDataDirectory(), entry.first, m_navMeshes[entry.first]))
				{
					return false;
				}
			}
			return true;
		}

		// 프로젝트 레벨의 패키지 경로 형식과 목적지를 자를 맵 경계를 확인한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				if (row.GetMinXCm() >= row.GetMaxXCm() || row.GetMinYCm() >= row.GetMaxYCm())
				{
					return false;
				}

				const auto& path = row.GetLevelAssetPath();
				if (!path.starts_with("/Game/") || path.back() == '/' || path.find("//") != path.npos ||
					path.find_first_of("\\.:*?\"<>|' ,&!~@#(){}[]=;^%$`") != path.npos)
				{
					return false;
				}
				for (const unsigned char ch : path)
				{
					if (ch < 32 || ch == 127)
					{
						return false;
					}
				}
			}
			return true;
		}

	private:
		std::unordered_map<std::uint32_t, GameCoreLib::Navigation::CNavMesh> m_navMeshes;
	};
}
