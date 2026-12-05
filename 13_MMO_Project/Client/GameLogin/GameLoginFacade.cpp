#include "pch.h"
#include <cmath>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "GameLoginId.h"
#include "SClientNetworkSettings.h"
#include "GameLoginFacade.h"
#include "Client/GameDataAll.g.h"

namespace GameLoginBridge
{
	namespace
	{
		constexpr BYTE kPacketCode = 0x77;
		constexpr DWORD kTimeoutMilliseconds = 10000;
		using Clock = std::chrono::steady_clock;

		GameCoreLib::SCoord2D TravelVelocity(double x, double y, const std::optional<GameCoreLib::SCoord2D>& destination,
			double speedCmPerSecond) noexcept
		{
			if (!destination)
			{
				return {};
			}
			const double dx = destination->m_xCm - x;
			const double dy = destination->m_yCm - y;
			const double distance = std::hypot(dx, dy);
			if (distance <= 0)
			{
				return {};
			}
			return GameCoreLib::SCoord2D{speedCmPerSecond * dx / distance, speedCmPerSecond * dy / distance};
		}

		class CAttempt final : public Game::GameClient
		{
		public:
			explicit CAttempt(ClientNetworkLib::CClientManager& network) noexcept
				: GameClient(network)
			{
			}

			using GameClient::GetMoveSpeedCmPerSecond;
			std::wstring m_loginId;
			bool m_hasFailed = false;
			INearbyActors* m_pNearby = nullptr; // Tick 호출 중에만 빌린다.

		private:
			void onObservedSpawn(std::uint64_t id, const Game::SObservedObject& object) noexcept override
			{
				if (!m_pNearby)
				{
					return;
				}
				m_pNearby->Spawn(id, object.m_xCm, object.m_yCm, object.m_nickname.c_str());
				onObservedPosition(id, object.m_xCm, object.m_yCm, false);
			}
			void onObservedDespawn(std::uint64_t id) noexcept override
			{
				if (m_pNearby)
				{
					m_pNearby->Despawn(id);
				}
			}
			void onObservedPosition(std::uint64_t id, double x, double y, bool isCorrection) noexcept override
			{
				if (!m_pNearby)
				{
					return;
				}
				const auto velocity = TravelVelocity(x, y, GetObservedDestination(id), GetMoveSpeedCmPerSecond());
				m_pNearby->Move(id, x, y, isCorrection, velocity.m_xCm, velocity.m_yCm);
			}
			void onObservedClear() noexcept override
			{
				if (m_pNearby)
				{
					m_pNearby->Clear();
				}
			}
			bool onConnect() noexcept override
			{
				m_hasFailed = !ReqLogin(m_loginId);
				return !m_hasFailed;
			}
			void onRecvRejected() noexcept override
			{
				m_hasFailed = true;
			}
			void onGameDisconnected(bool, DWORD) noexcept override
			{
				m_hasFailed = true;
			}
		};

		class CLogin final : public ILogin
		{
		public:
			explicit CLogin(unsigned short port) noexcept
				: m_port(port)
			{
			}
			~CLogin() override
			{
				close();
			}

			bool Submit(const wchar_t* pId) noexcept override
			{
				if (!pId || (m_phase != EPhase::Idle && m_phase != EPhase::Rejected && m_phase != EPhase::Failed))
				{
					return false;
				}
				size_t length = 0;
				while (length <= Game::kMaxLoginIdUnits && pId[length] != 0)
				{
					++length;
				}
				if (!Game::IsValidLoginId({pId, length}))
				{
					return false;
				}
				try
				{
					if (!m_upClient)
					{
						ClientNetworkLib::SClientNetworkSettings settings;
						settings.m_packetMode = NetworkCommonLib::EPacketMode::Lan;
						if (!m_network.Init(settings))
						{
							return fail();
						}
						m_upClient = std::make_unique<CAttempt>(m_network);
					}
					m_upClient->m_loginId.assign(pId, length);
				}
				catch (const std::bad_alloc&)
				{
					return fail();
				}
				if (m_phase == EPhase::Rejected)
				{
					if (!m_upClient->ReqLogin(m_upClient->m_loginId))
					{
						return fail();
					}
					m_phase = EPhase::Waiting;
				}
				else
				{
					// TEMP: 빌드 서버(Jenkins Run_GameServer) 접속 확인용. 확인 후 127.0.0.1로 되돌린다.
					if (!m_upClient->Connect("100.95.10.123", m_port, kPacketCode, kTimeoutMilliseconds))
					{
						return fail();
					}
					m_phase = EPhase::Connecting;
				}
				m_deadline = Clock::now() + std::chrono::milliseconds(kTimeoutMilliseconds);
				return true;
			}

			void Tick(INearbyActors* pNearby) noexcept override
			{
				if (!m_upClient)
				{
					return;
				}
				if ((m_phase == EPhase::Connecting || m_phase == EPhase::Waiting) && Clock::now() >= m_deadline)
				{
					fail();
					return;
				}
				m_upClient->m_pNearby = pNearby;
				m_upClient->Tick();
				m_upClient->m_pNearby = nullptr;
				if (m_upClient->m_hasFailed)
				{
					fail();
					return;
				}
				using State = Game::GameClient::ELoginState;
				switch (m_upClient->GetLoginState())
				{
				case State::Idle:
					break;
				case State::Waiting:
					m_phase = EPhase::Waiting;
					break;
				case State::Rejected:
					m_phase = EPhase::Rejected;
					break;
				case State::Accepted:
					m_phase = EPhase::Accepted;
					break;
				}
			}

			bool GetApprovedWorld(unsigned int& outMapId, unsigned long long& outInstanceId) const noexcept override
			{
				if (!m_upClient)
				{
					return false;
				}
				const auto& world = m_upClient->GetWorldMove();
				// 로딩 응답을 주고받은 뒤에도 거절되거나 정리되기 전까지 승인은 유효하다.
				using State = Game::CWorldMoveResponse::EState;
				const State state = world.GetState();
				if (state != State::Loading && state != State::AwaitingCompletion && state != State::Completed)
				{
					return false;
				}
				outMapId = world.GetMapId();
				outInstanceId = world.GetInstanceId();
				return true;
			}
			bool GetSelfSpawn(unsigned long long& outId, int& outX, int& outY) const noexcept override
			{
				return m_upClient && m_upClient->GetWorldMove().GetSelfSpawn(outId, outX, outY);
			}
			bool LoadGameData(const wchar_t* pClientDataRoot) noexcept override
			{
				if (m_upGameData)
				{
					return true;
				}
				if (pClientDataRoot == nullptr || *pClientDataRoot == 0)
				{
					return false;
				}
				try
				{
					m_upGameData = GameData::Client::CGameDataTables::Load(pClientDataRoot);
				}
				catch (const std::exception&)
				{
					return false;
				}
				return m_upGameData != nullptr;
			}
			bool ConfigureMovement(unsigned int mapId, double tickSeconds) noexcept override
			{
				if (!m_upClient || !m_upGameData)
				{
					return false;
				}
				const auto& world = m_upClient->GetWorldMove();
				if (world.GetState() != Game::CWorldMoveResponse::EState::Loading || mapId != world.GetMapId())
				{
					return false;
				}
				return m_upClient->ConfigureSelfMovement(tickSeconds);
			}
			bool StartSelfMove(double x, double y, bool isHeld) noexcept override
			{
				return m_upClient && m_upClient->StartSelfMove(x, y, isHeld);
			}
			bool StopSelfMove() noexcept override
			{
				return m_upClient && m_upClient->StopSelfMove();
			}
			void StepMovement(INearbyActors* pNearby) noexcept override
			{
				if (!m_upClient)
				{
					return;
				}
				m_upClient->StepSelfMovement();
				m_upClient->m_pNearby = pNearby;
				m_upClient->StepNearbyMovement();
				m_upClient->m_pNearby = nullptr;
			}
			unsigned long long GetPendingMoveCount() const noexcept override
			{
				return m_upClient ? m_upClient->GetPendingMoveCount() : 0;
			}
			bool GetSelfMotion(double& outX, double& outY, double& outVx, double& outVy) const noexcept override
			{
				if (!m_upClient || !m_upClient->GetSelfMovement())
				{
					return false;
				}
				const auto position = m_upClient->GetSelfMovement()->GetPosition();
				outX = position.m_xCm;
				outY = position.m_yCm;
				const auto velocity = TravelVelocity(outX, outY, m_upClient->GetSelfMovement()->GetDestination(),
					m_upClient->GetMoveSpeedCmPerSecond());
				outVx = velocity.m_xCm;
				outVy = velocity.m_yCm;
				return true;
			}
			bool RequestCompletion() noexcept override
			{
				return m_upClient && m_upClient->ReqWorldMoveCompletion();
			}
			EPhase GetPhase() const noexcept override
			{
				return m_phase;
			}
			unsigned long long GetCharacterId() const noexcept override
			{
				return m_upClient ? m_upClient->GetCharacterData().m_characterId : 0;
			}
			unsigned int GetLastLogoutMap() const noexcept override
			{
				return m_upClient ? m_upClient->GetCharacterData().m_lastLogoutMap : 0;
			}

		private:
			void close() noexcept
			{
				if (m_upClient)
				{
					m_upClient->Disconnect();
				}
				m_network.Stop();
				m_upClient.reset();
			}
			bool fail() noexcept
			{
				close();
				m_phase = EPhase::Failed;
				return false;
			}

		private:
			// 클라이언트 테이블 묶음은 프로세스에 하나라 세션이 끝날 때까지 한 번 로드한 것을 쓴다.
			std::unique_ptr<GameData::Client::CGameDataTables> m_upGameData;
			ClientNetworkLib::CClientManager m_network;
			std::unique_ptr<CAttempt> m_upClient;
			unsigned short m_port;
			EPhase m_phase = EPhase::Idle;
			Clock::time_point m_deadline{};
		};
	}

	ILogin* Create(unsigned short port) noexcept
	{
		return port ? new (std::nothrow) CLogin(port) : nullptr;
	}

	void Destroy(ILogin* pLogin) noexcept
	{
		delete pLogin;
	}
}
