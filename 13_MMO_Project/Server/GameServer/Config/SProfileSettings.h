#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace GameServer::Config
{
	struct SProfileSettings
	{
		std::chrono::seconds 		m_interval;					// 프로파일 CSV 출력 주기. 0이면 종료 때만 쓴다.
		std::chrono::milliseconds 	m_slowHandlerThreshold;		// 패킷 처리가 이 시간을 넘으면 로그를 남긴다. 0이면 끈다.

		// Profile 섹션을 검증한다.
		// - 성공: outSettings에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outSettings는 바꾸지 않고 outError는 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SProfileSettings &outSettings, const wchar_t *&outError);
	};
}
