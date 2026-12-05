#include "pch.h"
#include "SContentsRuntimeSettings.h"
#include "MHLib/utils/SLoggingSettings.h"
#include "SWorldSettings.h"
#include "SProfileSettings.h"
#include "SMetricsSettings.h"
#include "SGameServerConfig.h"

namespace GameServer
{
	bool SGameServerConfig::Load(MHLib::utils::CFileLoader &loader, SGameServerConfig &outConfig, const wchar_t *&outError)
	{
		return ServerNetworkLib::SServerNetworkSettings::Load(loader, outConfig.m_network, outError)
			&& ContentsRuntimeLib::SContentsRuntimeSettings::Load(loader, outConfig.m_contents, outError)
			&& MHLib::utils::SLoggingSettings::Load(loader, outConfig.m_logging, outError)
			&& SWorldSettings::Load(loader, outConfig.m_world, outError)
			&& SProfileSettings::Load(loader, outConfig.m_profile, outError)
			&& MetricsLib::SMetricsSettings::Load(loader, outConfig.m_metrics, outError);
	}
}
