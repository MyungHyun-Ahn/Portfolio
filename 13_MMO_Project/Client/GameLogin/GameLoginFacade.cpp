#include "pch.h"
#include <cmath>
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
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

		GameCoreLib::SCoord2D TravelVelocity(double x, double y, const std::optional<GameCoreLib::SCoord2D>& destination, double speed) noexcept
		{
			if (!destination) return {};
			const double dx = destination->m_xCm - x, dy = destination->m_yCm - y;
			const double distance = std::hypot(dx, dy);
			return distance > 0 ? GameCoreLib::SCoord2D{speed * dx / distance, speed * dy / distance} : GameCoreLib::SCoord2D{};
		}

		class CAttempt final : public Game::GameClient
		{
		public:
			explicit CAttempt(ClientNetworkLib::CClientManager& network) noexcept : GameClient(network) {}

			using GameClient::GetMoveSpeed;
			std::wstring m_loginId;
			bool m_failed = false;
			INearbyActors* m_nearby = nullptr; // Tick 호출 중에만 빌린다.

		private:
			void onObservedSpawn(std::uint64_t id, const Game::SObservedObject& object) noexcept override
			{
				if (!m_nearby) return;
				m_nearby->Spawn(id, object.m_xCm, object.m_yCm, object.m_nickname.c_str());
				onObservedPosition(id, object.m_xCm, object.m_yCm, false);
			}
			void onObservedDespawn(std::uint64_t id) noexcept override { if (m_nearby) m_nearby->Despawn(id); }
			void onObservedPosition(std::uint64_t id, double x, double y, bool correction) noexcept override
			{
				if (!m_nearby) return;
				const auto velocity = TravelVelocity(x, y, GetObservedDestination(id), GetMoveSpeed());
				m_nearby->Move(id, x, y, correction, velocity.m_xCm, velocity.m_yCm);
			}
			void onObservedClear() noexcept override { if (m_nearby) m_nearby->Clear(); }
			bool onConnect() noexcept override
			{
				m_failed = !ReqLogin(m_loginId);
				return !m_failed;
			}
			void onRecvRejected() noexcept override { m_failed = true; }
			void onGameDisconnected(bool, DWORD) noexcept override { m_failed = true; }
		};

		class CLogin final : public ILogin
		{
		public:
			explicit CLogin(unsigned short port) noexcept : m_port(port) {}
			~CLogin() override { close(); }

			bool Submit(const wchar_t* pId) noexcept override
			{
				if (!pId || (m_phase != Phase::Idle && m_phase != Phase::Rejected && m_phase != Phase::Failed))
					return false;
				size_t length = 0;
				while (length <= Game::kMaxLoginIdUnits && pId[length] != 0)
					++length;
				if (!Game::IsValidLoginId({pId, length}))
					return false;
				try
				{
					if (!m_client)
					{
						ClientNetworkLib::SClientNetworkSettings settings;
						settings.m_packetMode = NetworkCommonLib::EPacketMode::Lan;
						if (!m_network.Init(settings))
							return fail();
						m_client = std::make_unique<CAttempt>(m_network);
					}
					m_client->m_loginId.assign(pId, length);
				}
				catch (const std::bad_alloc&)
				{
					return fail();
				}
				if (m_phase == Phase::Rejected)
				{
					if (!m_client->ReqLogin(m_client->m_loginId))
						return fail();
					m_phase = Phase::Waiting;
				}
				else
				{
					if (!m_client->Connect("127.0.0.1", m_port, kPacketCode, kTimeoutMilliseconds))
						return fail();
					m_phase = Phase::Connecting;
				}
				m_deadline = Clock::now() + std::chrono::milliseconds(kTimeoutMilliseconds);
				return true;
			}

			void Tick(INearbyActors* nearby) noexcept override
			{
				if (!m_client)
					return;
				if ((m_phase == Phase::Connecting || m_phase == Phase::Waiting) && Clock::now() >= m_deadline)
				{
					fail();
					return;
				}
				m_client->m_nearby = nearby;
				m_client->Tick();
				m_client->m_nearby = nullptr;
				if (m_client->m_failed)
				{
					fail();
					return;
				}
				using State = Game::GameClient::ELoginState;
				switch (m_client->GetLoginState())
				{
				case State::Idle: break;
				case State::Waiting: m_phase = Phase::Waiting; break;
				case State::Rejected: m_phase = Phase::Rejected; break;
				case State::Accepted: m_phase = Phase::Accepted; break;
				}
			}

			bool GetApprovedWorld(unsigned int& mapId, unsigned long long& instanceId) const noexcept override
			{
				if (!m_client) return false;
				const auto& world = m_client->GetWorldMove();
				// Approval remains valid after the loading handshake, until rejection or teardown.
				using State = Game::CWorldMoveResponse::EState;
				const State state = world.GetState();
				if (state != State::Loading && state != State::AwaitingCompletion && state != State::Completed) return false;
				mapId = world.GetMapId();
				instanceId = world.GetInstanceId();
				return true;
			}
			bool GetSelfSpawn(unsigned long long& id, int& x, int& y) const noexcept override
			{
				return m_client && m_client->GetWorldMove().GetSelfSpawn(id, x, y);
			}
			bool ConfigureMovement(const wchar_t* clientDataRoot, unsigned int mapId, double tickSeconds) noexcept override
			{
				if (!clientDataRoot || !*clientDataRoot || !m_client) return false;
				const auto& world = m_client->GetWorldMove();
				if (world.GetState() != Game::CWorldMoveResponse::EState::Loading || mapId != world.GetMapId()) return false;
				try
				{
					namespace Data = GameData::Client;
					// Copy the settings while the generated lookup bundle owns its rows.
					const auto tables = Data::CGameDataTables::Load(clientDataRoot);
					if (!tables) return false;
					constexpr unsigned int kBaseCharacterStatsId = 1;
					const auto* stats = Data::Player::CCharacterBaseStatsTable::Find(kBaseCharacterStatsId);
					const auto* map = Data::World::CMapTable::Find(mapId);
					return stats && map && m_client->ConfigureSelfMovement(stats->GetMoveSpeedCmPerSecond(), tickSeconds,
						map->GetMinXCm(), map->GetMinYCm(), map->GetMaxXCm(), map->GetMaxYCm());
				}
				catch (const std::exception&)
				{
					return false;
				}
			}
			bool StartSelfMove(double x, double y) noexcept override { return m_client && m_client->StartSelfMove(x, y); }
			bool StopSelfMove() noexcept override { return m_client && m_client->StopSelfMove(); }
			void StepMovement(INearbyActors* nearby) noexcept override
			{
				if (!m_client) return;
				m_client->StepSelfMovement();
				m_client->m_nearby = nearby;
				m_client->StepNearbyMovement();
				m_client->m_nearby = nullptr;
			}
			unsigned long long GetPendingMoveCount() const noexcept override { return m_client ? m_client->GetPendingMoveCount() : 0; }
			bool GetSelfMotion(double& x, double& y, double& vx, double& vy) const noexcept override
			{
				if (!m_client || !m_client->GetSelfMovement()) return false;
				const auto position = m_client->GetSelfMovement()->GetPosition();
				x = position.m_xCm;
				y = position.m_yCm;
				const auto velocity = TravelVelocity(x, y, m_client->GetSelfMovement()->GetDestination(), m_client->GetMoveSpeed());
				vx = velocity.m_xCm;
				vy = velocity.m_yCm;
				return true;
			}
			bool RequestCompletion() noexcept override { return m_client && m_client->ReqWorldMoveCompletion(); }
			Phase GetPhase() const noexcept override { return m_phase; }
			unsigned long long GetCharacterId() const noexcept override { return m_client ? m_client->GetCharacterData().m_characterId : 0; }
			unsigned int GetLastLogoutMap() const noexcept override { return m_client ? m_client->GetCharacterData().m_lastLogoutMap : 0; }

		private:
			void close() noexcept
			{
				if (m_client)
					m_client->Disconnect();
				m_network.Stop();
				m_client.reset();
			}
			bool fail() noexcept
			{
				close();
				m_phase = Phase::Failed;
				return false;
			}

		private:
			ClientNetworkLib::CClientManager m_network;
			std::unique_ptr<CAttempt> m_client;
			unsigned short m_port;
			Phase m_phase = Phase::Idle;
			Clock::time_point m_deadline{};
		};
	}

	ILogin* Create(unsigned short port) noexcept
	{
		return port ? new (std::nothrow) CLogin(port) : nullptr;
	}

	void Destroy(ILogin* pLogin) noexcept { delete pLogin; }
}
