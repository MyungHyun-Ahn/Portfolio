#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace GameServer::Config
{
	// Config.conf 전체. Main이 한 번 읽어 로거·프로파일러 시작에 쓰고 CGameServer에 넘긴다.
	// 사용하는 소스는 각 설정 헤더를 먼저 포함한다.
	struct SGameServerConfig
	{
		ServerNetworkLib::SServerNetworkSettings 		m_network;
		ContentsRuntimeLib::SContentsRuntimeSettings 	m_contents;
		MHLib::utils::SLoggingSettings 					m_logging;
		SWorldSettings 									m_world;
		SProfileSettings 								m_profile;
		MetricsLib::SMetricsSettings 					m_metrics;

		// 모든 구역을 검증한다.
		// - 성공: outConfig에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outError는 처음 실패한 구역의 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SGameServerConfig &outConfig, const wchar_t *&outError);
	};
}
