#include "pch.h"
#include "SProfileSettings.h"

namespace GameServer
{
	bool SProfileSettings::Load(MHLib::utils::CFileLoader &loader, SProfileSettings &outSettings, const wchar_t *&outError)
	{
		constexpr int64 kMaxIntervalSeconds = 86400;
		int64 intervalSeconds = 0;
		if (!loader.Load(L"Profile", L"PROFILE_INTERVAL_SEC", &intervalSeconds) || intervalSeconds < 0
			|| intervalSeconds > kMaxIntervalSeconds)
		{
			static const std::wstring intervalError = L"Profile: PROFILE_INTERVAL_SEC must be an integer (0.."
				+ std::to_wstring(kMaxIntervalSeconds) + L")";
			outError = intervalError.c_str();
			return false;
		}
		outSettings.m_interval = std::chrono::seconds(intervalSeconds);
		outError = nullptr;
		return true;
	}
}
