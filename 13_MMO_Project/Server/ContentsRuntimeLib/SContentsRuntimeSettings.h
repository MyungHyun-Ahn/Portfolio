#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace ContentsRuntimeLib
{
	struct SContentsRuntimeSettings
	{
		std::size_t m_workerCount;
		std::chrono::milliseconds m_frameInterval;
		DelegatePolicies::EDelegatePolicy m_delegatePolicy;

		// ContentsRuntime 섹션을 검증하고 FPS를 프레임 간격으로 환산한다.
		// - 성공: outSettings에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outSettings는 바꾸지 않고 outError는 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SContentsRuntimeSettings &outSettings, const wchar_t *&outError);
	};
}
