#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace GameServer::Config
{
	struct SWorldSettings
	{
		uint32 m_sectorViewRadius;

		// World 섹션을 검증한다.
		// - 성공: outSettings에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outSettings는 바꾸지 않고 outError는 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SWorldSettings &outSettings, const wchar_t *&outError);
	};
}
