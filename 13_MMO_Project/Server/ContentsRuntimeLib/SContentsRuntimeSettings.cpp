#include "ContentsRuntimeLibPch.h"
#include "SContentsRuntimeSettings.h"

namespace ContentsRuntimeLib
{
	bool SContentsRuntimeSettings::Load(MHLib::utils::CFileLoader &loader, SContentsRuntimeSettings &outSettings,
		const wchar_t *&outError)
	{
		constexpr const wchar_t *kSection = L"ContentsRuntime";
		std::wstring misplaced;
		outError = L"CONTENTS_WORKER_COUNT belongs in ContentsRuntime:";
		if (loader.Load(L"Server", L"CONTENTS_WORKER_COUNT", &misplaced))
			return false;
		outError = L"CONTENTS_FPS belongs in ContentsRuntime:";
		if (loader.Load(L"Server", L"CONTENTS_FPS", &misplaced))
			return false;

		INT64 workerCount = 0;
		outError = L"ContentsRuntime: CONTENTS_WORKER_COUNT must be an integer (1..64)";
		if (!loader.Load(kSection, L"CONTENTS_WORKER_COUNT", &workerCount) || workerCount < 1 || workerCount > 64)
			return false;

		INT64 fps = 0;
		outError = L"ContentsRuntime: CONTENTS_FPS must be an integer (1..1000)";
		if (!loader.Load(kSection, L"CONTENTS_FPS", &fps) || fps < 1 || fps > 1000)
			return false;

		// 없으면 None이다. 있으면 정해진 이름이어야 한다.
		auto delegatePolicy = DelegatePolicies::EDelegatePolicy::None;
		std::wstring policyName;
		if (loader.Load(kSection, L"DELEGATE_POLICY", &policyName))
		{
			outError = L"ContentsRuntime: DELEGATE_POLICY must be None or PersistentOverload";
			if (policyName == L"PersistentOverload")
			{
				delegatePolicy = DelegatePolicies::EDelegatePolicy::PersistentOverload;
			}
			else if (policyName != L"None")
			{
				return false;
			}
		}

		outSettings.m_workerCount = static_cast<std::size_t>(workerCount);
		outSettings.m_frameInterval = std::chrono::milliseconds{1000 / fps};
		outSettings.m_delegatePolicy = delegatePolicy;
		outError = nullptr;
		return true;
	}
}
