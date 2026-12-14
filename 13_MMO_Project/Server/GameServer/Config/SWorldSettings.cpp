#include "pch.h"
#include "Config/SWorldSettings.h"

namespace GameServer::Config
{
	bool SWorldSettings::Load(MHLib::utils::CFileLoader &loader, SWorldSettings &outSettings, const wchar_t *&outError)
	{
		constexpr int64 kMaxSectorViewRadius = 4;
		int64 radius = 0;
		if (!loader.Load(L"World", L"SECTOR_VIEW_RADIUS", &radius) || radius < 0 || radius > kMaxSectorViewRadius)
		{
			static const std::wstring radiusError = L"World: SECTOR_VIEW_RADIUS must be an integer (0.."
				+ std::to_wstring(kMaxSectorViewRadius) + L")";
			outError = radiusError.c_str();
			return false;
		}
		outSettings.m_sectorViewRadius = static_cast<uint32>(radius);
		outError = nullptr;
		return true;
	}
}
