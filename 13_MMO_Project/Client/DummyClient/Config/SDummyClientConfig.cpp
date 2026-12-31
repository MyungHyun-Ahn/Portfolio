#include "pch.h"
#include <algorithm>
#include "LoginId.h"
#include "SClientNetworkSettings.h"
#include "Move/SMoveBehaviorConfig.h"
#include "Hunt/SHuntBehaviorConfig.h"
#include "Config/SReconnectConfig.h"
#include "View/SViewConfig.h"
#include "Config/SDummyClientConfig.h"

namespace DummyClient::Config
{
	namespace
	{
		constexpr auto kSection = L"DummyClient";
		constexpr auto kMoveSection = L"Move";
		constexpr auto kHuntSection = L"Hunt";
		constexpr auto kViewSection = L"View";
		constexpr auto kReconnectSection = L"Reconnect";

		// 키가 없으면 기본값을 유지한다. 필수 키가 없거나 값이 범위를 벗어나면 실패한다.
		template<class TValue>
		bool LoadNumber(MHLib::utils::CFileLoader &loader, const WCHAR *pKey, INT64 minValue, INT64 maxValue,
			TValue &outValue, bool isRequired = false, const WCHAR *pSection = kSection)
		{
			std::wstring text;
			if (!loader.Load(pSection, pKey, &text))
			{
				return !isRequired;
			}
			INT64 number = 0;
			if (!loader.Load(pSection, pKey, &number) || number < minValue || number > maxValue)
			{
				return false;
			}
			outValue = static_cast<TValue>(number);
			return true;
		}

		// 쉼표로 나눈 ID 목록(예: 1,2,3,5). 빈 칸, 숫자가 아닌 값, 0, 중복이 있으면 실패한다.
		bool ParseIdList(const std::wstring &text, std::vector<std::uint32_t> &outIds)
		{
			std::vector<std::uint32_t> ids;
			size_t start = 0;
			while (true)
			{
				const size_t end = text.find(L',', start);
				const std::wstring token = text.substr(start, end - start);
				if (token.empty() || token.find_first_not_of(L"0123456789") != std::wstring::npos)
				{
					return false;
				}
				const unsigned long long id = std::wcstoull(token.c_str(), nullptr, 10);
				if (id == 0 || id > MAXDWORD || std::find(ids.begin(), ids.end(), static_cast<std::uint32_t>(id)) != ids.end())
				{
					return false;
				}
				ids.push_back(static_cast<std::uint32_t>(id));
				if (end == std::wstring::npos)
				{
					break;
				}
				start = end + 1;
			}
			outIds = std::move(ids);
			return true;
		}
		// 기존 로더에 넘기기 전에 파일 존재와 UTF-16LE BOM만 확인한다.
		bool IsUtf16ConfigFile(const std::filesystem::path &path)
		{
			HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
				nullptr);
			if (file == INVALID_HANDLE_VALUE)
			{
				return false;
			}
			LARGE_INTEGER size{};
			BYTE bom[2]{};
			DWORD bytes = 0;
			const bool isValid = GetFileSizeEx(file, &size) && size.QuadPart >= 4 && size.QuadPart % 2 == 0
				&& ReadFile(file, bom, sizeof(bom), &bytes, nullptr) && bytes == sizeof(bom) && bom[0] == 0xff && bom[1] == 0xfe;
			CloseHandle(file);
			return isValid;
		}
	}

	const char *SDummyClientConfig::Load(const std::filesystem::path &path, ClientNetworkLib::SClientNetworkSettings &outNetwork,
		SDummyClientConfig &outConfig)
	{
		if (!IsUtf16ConfigFile(path))
		{
			return "config_file_unreadable_or_invalid_encoding";
		}
		MHLib::utils::CFileLoader loader;
		if (!loader.Parse(path.c_str()))
		{
			return "config_parse_failed";
		}

		SDummyClientConfig config;
		std::wstring text;
		IN_ADDR address{};
		// 접속 대상 서버의 구체적인 IPv4. 루프백 외에 빌드 노드 같은 원격 서버 주소도 받는다.
		if (!loader.Load(kSection, L"IP", &text) || InetPtonW(AF_INET, text.c_str(), &address) != 1
			|| address.S_un.S_addr == INADDR_ANY)
		{
			return "config_ip_invalid";
		}
		config.m_ip = ToAsciiString(text);

		ClientNetworkLib::SClientNetworkSettings network{};
		const wchar_t *pError = nullptr;
		if (!ClientNetworkLib::SClientNetworkSettings::Load(loader, network, pError))
		{
			return pError == ClientNetworkLib::SClientNetworkSettings::kPacketModeError
				? "config_packet_mode_invalid" : "config_network_limits_invalid";
		}

		if (!LoadNumber(loader, L"PORT", 1, 65535, config.m_port, true)
			|| !LoadNumber(loader, L"CLIENT_COUNT", 1, kMaxBotNumber, config.m_clientCount))
		{
			return "config_port_or_client_count_invalid";
		}

		// 로그인 ID는 접두사 + 5자리 번호이며 서버의 로그인 ID 규칙(영문·숫자·_ 1~20자)을 지켜야 한다.
		if (loader.Load(kSection, L"BOT_PREFIX", &text))
		{
			config.m_botPrefix = text;
		}
		if (config.m_botPrefix.empty()
			|| !GameClientLib::IsValidLoginId(config.m_botPrefix + std::wstring(kBotNumberDigits, L'0')))
		{
			return "config_bot_prefix_invalid";
		}
		if (!LoadNumber(loader, L"ACCOUNT_BASE", 1, kMaxBotNumber - (config.m_clientCount - 1), config.m_accountBase))
		{
			return "config_account_base_invalid";
		}

		if (!LoadNumber(loader, L"APP_WORKER_COUNT", 1, 16, config.m_appWorkerCount))
		{
			return "config_app_worker_count_invalid";
		}
		if (!LoadNumber(loader, L"CONNECT_INTERVAL_MS", 1, MAXDWORD, config.m_connectIntervalMilliseconds)
			|| !LoadNumber(loader, L"CONNECT_ATTEMPTS_PER_INTERVAL", 1, MAXDWORD, config.m_connectAttemptsPerInterval))
		{
			return "config_connect_schedule_invalid";
		}
		if (!LoadNumber(loader, L"CONNECT_TIMEOUT_MS", 1, MAXDWORD, config.m_connectTimeoutMilliseconds)
			|| !LoadNumber(loader, L"LOGIN_TIMEOUT_MS", 1, MAXDWORD, config.m_loginTimeoutMilliseconds)
			|| !LoadNumber(loader, L"WORLD_ENTRY_TIMEOUT_MS", 1, MAXDWORD, config.m_worldEntryTimeoutMilliseconds)
			|| !LoadNumber(loader, L"DRAIN_TIMEOUT_MS", 1, MAXDWORD, config.m_drainTimeoutMilliseconds))
		{
			return "config_timeout_invalid";
		}
		if (!LoadNumber(loader, L"TICK_INTERVAL_MS", 1, 100, config.m_tickIntervalMilliseconds)
			|| !LoadNumber(loader, L"MOVE_TICK_MS", 1, 1000, config.m_moveTickMilliseconds)
			|| !LoadNumber(loader, L"RUN_DURATION_MS", 1, MAXDWORD, config.m_runDurationMilliseconds))
		{
			return "config_schedule_invalid";
		}
		if (!LoadNumber(loader, L"FIELD_MAP_ID", 0, MAXDWORD, config.m_fieldMapId))
		{
			return "config_field_map_id_invalid";
		}
		DWORD isRevivedInPlace = config.m_isRevivedInPlace ? 1 : 0;
		if (!LoadNumber(loader, L"REVIVE_IN_PLACE", 0, 1, isRevivedInPlace))
		{
			return "config_revive_in_place_invalid";
		}
		config.m_isRevivedInPlace = isRevivedInPlace != 0;
		if (loader.Load(kSection, L"TEST_MODE", &text))
		{
			if (text == L"Consistency")
			{
				config.m_testMode = ETestMode::Consistency;
			}
			else if (text == L"Load")
			{
				config.m_testMode = ETestMode::Load;
			}
			else
			{
				return "config_test_mode_invalid";
			}
		}
		// Move 구역: 거리와 대기 시간은 최소가 최대 이하, 정지와 방향 전환 확률의 합은 100 % 이하여야 한다.
		auto &move = config.m_move;
		DWORD isMoveEnabled = move.m_isEnabled ? 1 : 0;
		constexpr DWORD kMaxMoveDistanceCm = 100000;
		if (!LoadNumber(loader, L"ENABLED", 0, 1, isMoveEnabled, false, kMoveSection)
			|| !LoadNumber(loader, L"MOVE_MIN_DISTANCE_CM", 1, kMaxMoveDistanceCm, move.m_minDistanceCm, false, kMoveSection)
			|| !LoadNumber(loader, L"MOVE_MAX_DISTANCE_CM", 1, kMaxMoveDistanceCm, move.m_maxDistanceCm, false, kMoveSection)
			|| !LoadNumber(loader, L"DECISION_INTERVAL_MS", 1, MAXDWORD, move.m_decisionIntervalMilliseconds, false, kMoveSection)
			|| !LoadNumber(loader, L"REDIRECT_PROBABILITY_BPS", 0, Move::SMoveBehaviorConfig::kProbabilityScale,
				move.m_redirectProbabilityBps, false, kMoveSection)
			|| !LoadNumber(loader, L"STOP_PROBABILITY_BPS", 0, Move::SMoveBehaviorConfig::kProbabilityScale,
				move.m_stopProbabilityBps, false, kMoveSection)
			|| !LoadNumber(loader, L"IDLE_MIN_MS", 0, MAXDWORD, move.m_idleMinMilliseconds, false, kMoveSection)
			|| !LoadNumber(loader, L"IDLE_MAX_MS", 0, MAXDWORD, move.m_idleMaxMilliseconds, false, kMoveSection)
			|| !LoadNumber(loader, L"SELF_SPEED_PERCENT", 10, 1000, move.m_selfSpeedPercent, false, kMoveSection)
			|| !LoadNumber(loader, L"AREA_RADIUS_CM", 0, kMaxMoveDistanceCm, move.m_areaRadiusCm, false, kMoveSection)
			|| move.m_minDistanceCm > move.m_maxDistanceCm || move.m_idleMinMilliseconds > move.m_idleMaxMilliseconds
			|| move.m_stopProbabilityBps + move.m_redirectProbabilityBps > Move::SMoveBehaviorConfig::kProbabilityScale)
		{
			return "config_move_invalid";
		}
		move.m_isEnabled = isMoveEnabled != 0;

		// Hunt 구역: 켜면 스킬 목록이 있어야 하고, 이동 행동과 함께 쓸 수 없으며(이동 요청이 엉킨다), 몬스터가 있는 맵으로 옮겨야 한다.
		// 목록의 ID가 스킬 표에 있는지는 게임 데이터를 읽은 뒤 확인한다.
		auto &hunt = config.m_hunt;
		DWORD isHuntEnabled = hunt.m_isEnabled ? 1 : 0;
		if (!LoadNumber(loader, L"ENABLED", 0, 1, isHuntEnabled, false, kHuntSection)
			|| !LoadNumber(loader, L"TARGET_SEARCH_INTERVAL_MS", 1, MAXDWORD, hunt.m_targetSearchIntervalMilliseconds, false, kHuntSection)
			|| (loader.Load(kHuntSection, L"SKILL_IDS", &text) && !ParseIdList(text, hunt.m_skillIds)))
		{
			return "config_hunt_invalid";
		}
		hunt.m_isEnabled = isHuntEnabled != 0;
		if (hunt.m_isEnabled && (hunt.m_skillIds.empty() || move.m_isEnabled || config.m_fieldMapId == 0))
		{
			return "config_hunt_invalid";
		}

		// View 구역
		auto &view = config.m_view;
		DWORD isViewEnabled = view.m_isEnabled ? 1 : 0;
		DWORD isObserverDriftChecked = view.m_isObserverDriftChecked ? 1 : 0;
		constexpr DWORD kMaxObserverDriftLimitCm = 100000;
		if (!LoadNumber(loader, L"ENABLED", 0, 1, isViewEnabled, false, kViewSection)
			|| !LoadNumber(loader, L"OBSERVER_DRIFT_CHECK", 0, 1, isObserverDriftChecked, false, kViewSection)
			|| !LoadNumber(loader, L"OBSERVER_DRIFT_LIMIT_CM", 1, kMaxObserverDriftLimitCm, view.m_observerDriftLimitCm, false,
				kViewSection))
		{
			return "config_view_invalid";
		}
		view.m_isEnabled = isViewEnabled != 0;
		view.m_isObserverDriftChecked = isObserverDriftChecked != 0;

		// Reconnect 구역: 끊는 수가 0이면 재접속하지 않는다.
		auto &reconnect = config.m_reconnect;
		if (!LoadNumber(loader, L"DISCONNECT_INTERVAL_MS", 1, MAXDWORD, reconnect.m_disconnectIntervalMilliseconds, false,
				kReconnectSection)
			|| !LoadNumber(loader, L"DISCONNECT_COUNT_PER_INTERVAL", 0, kMaxBotNumber, reconnect.m_disconnectCountPerInterval, false,
				kReconnectSection))
		{
			return "config_reconnect_invalid";
		}
		if (loader.Load(kReconnectSection, L"DISCONNECT_MODE", &text))
		{
			if (text == L"Graceful")
			{
				reconnect.m_disconnectMode = EDisconnectMode::Graceful;
			}
			else if (text == L"Abrupt")
			{
				reconnect.m_disconnectMode = EDisconnectMode::Abrupt;
			}
			else if (text == L"Mixed")
			{
				reconnect.m_disconnectMode = EDisconnectMode::Mixed;
			}
			else
			{
				return "config_disconnect_mode_invalid";
			}
		}

		outNetwork = network;
		outConfig = std::move(config);
		return nullptr;
	}
}
