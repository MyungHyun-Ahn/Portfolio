#pragma once

namespace DummyClient
{
	class CDummyClient;
	struct SDummyRunStats;

	using TClock = std::chrono::steady_clock;
	using TMilliseconds = std::chrono::milliseconds;

	// 봇 하나의 세션 단계. 결과 파일의 단계 이름(kDummyPhaseNames)과 순서가 같아야 한다.
	enum class EDummyPhase
	{
		Idle,
		ConnectRequested,
		Connected,
		LoginPending,
		WorldEntryPending,
		WorldEntryCompletionPending,
		Ready,
		Closing,
		Terminal
	};

	inline constexpr std::array kDummyPhaseNames{
		"idle", "connect_requested", "connected", "login_pending", "world_move_pending", "completion_pending", "ready",
		"closing", "terminal"};

	// 검증을 마친 ASCII 문자열(IP, 로그인 ID)을 결과 파일과 소켓 API용 좁은 문자열로 바꾼다.
	inline std::string ToAsciiString(std::wstring_view text)
	{
		std::string result;
		result.reserve(text.size());
		for (const wchar_t unit : text)
		{
			result.push_back(static_cast<char>(unit));
		}
		return result;
	}
}

namespace DummyClient::Config
{
	struct SDummyClientConfig;
}

namespace DummyClient::Interface
{
	class IDummyBehavior;
	class IDummyValidator;
	struct SDummyEvent;
}
