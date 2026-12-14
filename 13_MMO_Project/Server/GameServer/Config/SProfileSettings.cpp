#include "pch.h"
#include "Config/SProfileSettings.h"

namespace GameServer::Config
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
		constexpr int64 kMaxSlowHandlerMilliseconds = 1000;
		int64 slowHandlerMilliseconds = 0;
		if (!loader.Load(L"Profile", L"SLOW_HANDLER_LOG_MS", &slowHandlerMilliseconds) || slowHandlerMilliseconds < 0
			|| slowHandlerMilliseconds > kMaxSlowHandlerMilliseconds)
		{
			static const std::wstring slowHandlerError = L"Profile: SLOW_HANDLER_LOG_MS must be an integer (0.."
				+ std::to_wstring(kMaxSlowHandlerMilliseconds) + L")";
			outError = slowHandlerError.c_str();
			return false;
		}
		outSettings.m_interval = std::chrono::seconds(intervalSeconds);
		outSettings.m_slowHandlerThreshold = std::chrono::milliseconds(slowHandlerMilliseconds);
		outError = nullptr;
		return true;
	}
}
