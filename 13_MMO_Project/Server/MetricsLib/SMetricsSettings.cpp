#include "MetricsLibPch.h"
#include "SMetricsSettings.h"

#pragma comment(lib, "Ws2_32.lib")

namespace MetricsLib
{
	bool SMetricsSettings::Load(MHLib::utils::CFileLoader &loader, SMetricsSettings &outSettings, const wchar_t *&outError)
	{
		constexpr const wchar_t *kSection = L"Server";
		INT64 port = 0;
		outError = L"Server: METRICS_PORT must be an integer (0..65535; 0 disables metrics)";
		if (!loader.Load(kSection, L"METRICS_PORT", &port) || port < 0 || port > 65535)
			return false;

		std::wstring bindAddress;
		IN_ADDR address{};
		outError = L"Server: METRICS_BIND_ADDRESS must be a specific IPv4 address";
		if (!loader.Load(kSection, L"METRICS_BIND_ADDRESS", &bindAddress)
			|| InetPtonW(AF_INET, bindAddress.c_str(), &address) != 1 || address.S_un.S_addr == INADDR_ANY)
			return false;

		outSettings.m_bindAddress.assign(bindAddress.begin(), bindAddress.end());
		outSettings.m_port = static_cast<std::uint16_t>(port);
		outError = nullptr;
		return true;
	}
}
