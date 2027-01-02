#include "pch.h"
#include <cmath>
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "LoginId.h"
#include "SClientNetworkSettings.h"
#include "GameClientFacade.h"
#include "Client/GameDataAll.g.h"
#include "Tables/Common/SkillHitArea.h"
#include "Packet/Game/Custom/GameProtocol.h"

namespace GameClientLib
{
	namespace
	{
		constexpr BYTE kPacketCode = 0x77;
		constexpr DWORD kTimeoutMilliseconds = 10000;
		using Clock = std::chrono::steady_clock;

		// 클라이언트 테이블 묶음은 프로세스에 하나다. 로그인 화면이 서버 목록을 읽을 때 로드하고 세션들이 함께 쓴다.
		std::unique_ptr<GameData::Client::CGameDataTables> g_upGameData;

		// 표시 문자열을 찾을 언어다. 앱 스레드만 읽고 쓴다.
		GameData::Language g_language = GameData::Language::Korean;

		GameCoreLib::Geometry::SCoord2D TravelVelocity(double x, double y,
			const std::optional<GameCoreLib::Geometry::SCoord2D>& destination,
			double speedCmPerSecond) noexcept
		{
			if (!destination)
			{
				return {};
			}
			const auto direction = GameCoreLib::Geometry::FindDirection({x, y}, *destination);
			if (!direction)
			{
				return {};
			}
			return GameCoreLib::Geometry::SCoord2D{direction->m_xCm * speedCmPerSecond, direction->m_yCm * speedCmPerSecond};
		}

		class CSessionPacketClient final : public Game::GameClient
		{
		public:
			explicit CSessionPacketClient(ClientNetworkLib::CClientManager& network) noexcept
				: GameClient(network)
			{
			}

			using GameClient::GetMoveSpeedCmPerSecond;
			std::wstring m_loginId;
			bool m_hasFailed = false;
			IGameClientListener* m_pNearby = nullptr; // 요청·틱에서 훅을 전달하는 동안만 빌린다.

		private:
			using Coord = GameCoreLib::Geometry::SCoord2D;
			void onSkillResponse(GameData::EResultCode result, std::uint32_t, std::uint32_t skill) noexcept override
			{
				using R = GameData::EResultCode;
				if (!m_pNearby || result == R::Success) return;
				unsigned int message = 1023;
				switch (result)
				{
				case R::UnknownSkill: message = 1024; break;
				case R::SkillCooldown: message = 1025; break;
				case R::SkillOutOfRange: message = 1026; break;
				default: break;
				}
				m_pNearby->SkillRejected(skill, message);
			}
			void onObservedSkillHit(std::uint64_t caster, std::uint32_t skill, std::uint64_t target, std::uint32_t damage, std::uint32_t hp) noexcept override
			{
				if (m_pNearby) m_pNearby->SkillHit(caster, skill, target, damage, hp);
			}
			void onHpChanged(std::uint64_t id, std::uint32_t hp) noexcept override
			{
				if (m_pNearby)
				{
					m_pNearby->HpChanged(id, hp);
				}
			}
			void onSelfSkillCast(std::uint32_t, std::uint32_t skill, Coord origin, Coord aim) noexcept override
			{
				std::uint64_t id;
				int x, y;
				if (m_pNearby && GetWorldEntry().GetSelfSpawn(id, x, y))
					m_pNearby->SkillCastStarted(id, skill, origin.m_xCm, origin.m_yCm, aim.m_xCm, aim.m_yCm);
			}
			void onObservedSkillCast(std::uint64_t id, std::uint32_t skill, Coord origin, Coord aim) noexcept override
			{
				if (m_pNearby) m_pNearby->SkillCastStarted(id, skill, origin.m_xCm, origin.m_yCm, aim.m_xCm, aim.m_yCm);
			}
			void onSelfSkill(std::uint32_t skill, Coord origin, Coord aim) noexcept override
			{
				std::uint64_t id;
				int x, y;
				if (m_pNearby && GetWorldEntry().GetSelfSpawn(id, x, y))
					m_pNearby->SkillActivated(id, skill, origin.m_xCm, origin.m_yCm, aim.m_xCm, aim.m_yCm);
			}
			void onObservedSkill(std::uint64_t id, std::uint32_t skill, Coord origin, Coord aim) noexcept override
			{
				if (m_pNearby) m_pNearby->SkillActivated(id, skill, origin.m_xCm, origin.m_yCm, aim.m_xCm, aim.m_yCm);
			}
			void onSelfSkillCastOrigin(std::uint32_t skill, Coord origin) noexcept override
			{
				std::uint64_t id;
				int x, y;
				if (m_pNearby && GetWorldEntry().GetSelfSpawn(id, x, y))
					m_pNearby->SkillCastOriginChanged(id, skill, origin.m_xCm, origin.m_yCm);
			}
			void onObservedSpawn(std::uint64_t id, const GameClientLib::SObservedObject& object) noexcept override
			{
				if (!m_pNearby)
				{
					return;
				}
				if (object.m_objectType == GameData::EObjectType::Monster)
				{
					m_pNearby->SpawnMonster(id, object.m_xCm, object.m_yCm, object.m_monsterId, object.m_hp, object.m_maxHp);
				}
				else if (object.m_objectType == GameData::EObjectType::AreaEffect)
				{
					SSkillArea area;
					if (GetSkillArea(object.m_skillId, object.m_xCm, object.m_yCm, object.m_aimXCm, object.m_aimYCm, area))
					{
						m_pNearby->SpawnAreaEffect(id, object.m_skillId, area);
					}
					return;
				}
				else if (object.m_objectType == GameData::EObjectType::Projectile)
				{
					m_pNearby->SpawnProjectile(id, object.m_xCm, object.m_yCm, object.m_casterId, object.m_skillId);
				}
				else if (object.m_objectType == GameData::EObjectType::Character)
				{
					m_pNearby->Spawn(id, object.m_xCm, object.m_yCm, object.m_nickname.c_str(), object.m_hp, object.m_maxHp);
				}
				else
				{
					return;
				}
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
				const auto velocity = TravelVelocity(x, y, GetObservedNextPoint(id), GetObservedObjects().at(id).m_moveSpeedCmPerSecond);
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
				m_hasFailed = !RequestLogin(m_loginId);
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

		class CGameClientSession final : public IGameClient
		{
		public:
			CGameClientSession(const char* pIp, unsigned short port)
				: m_ip(pIp)
				, m_port(port)
			{
			}
			~CGameClientSession() override
			{
				close();
			}

			bool SubmitLogin(const wchar_t* pId) noexcept override
			{
				if (!pId || (m_phase != ELoginPhase::Idle && m_phase != ELoginPhase::Rejected && m_phase != ELoginPhase::Failed))
				{
					return false;
				}
				size_t length = 0;
				while (length <= GameClientLib::kMaxLoginIdUnits && pId[length] != 0)
				{
					++length;
				}
				if (!GameClientLib::IsValidLoginId({pId, length}))
				{
					return false;
				}
				try
				{
					if (!m_upClient)
					{
						ClientNetworkLib::SClientNetworkSettings settings;
						settings.m_packetMode = NetworkCommonLib::EPacketMode::Net;
						// 입장 때 주변 객체 스폰 통지가 한 명당 패킷 하나씩 몰려온다. 기본값(512)이면 수백 명 맵에서 수신함이 넘쳐 끊긴다.
						// 더미 설정, 서버의 세션당 송신 큐 상한과 같은 값이다.
						settings.m_maxQueuedPacketCount = 4000;
						// 키는 프로세스 전역이다. 첫 세션의 네트워크를 시작하기 전에 설정한다.
						NetworkCommonLib::CEncryption::sm_packetKey = Game::kPacketKey;
						if (!m_network.Init(settings))
						{
							return fail();
						}
						m_upClient = std::make_unique<CSessionPacketClient>(m_network);
						m_upClient->SetApproach(m_approachMarginCm, m_approachHoldIntervalSeconds);
					}
					m_upClient->m_loginId.assign(pId, length);
				}
				catch (const std::bad_alloc&)
				{
					return fail();
				}
				if (m_phase == ELoginPhase::Rejected)
				{
					if (!m_upClient->RequestLogin(m_upClient->m_loginId))
					{
						return fail();
					}
					m_phase = ELoginPhase::Waiting;
				}
				else
				{
					if (!m_upClient->Connect(m_ip.c_str(), m_port, kPacketCode, kTimeoutMilliseconds))
					{
						return fail();
					}
					m_phase = ELoginPhase::Connecting;
				}
				m_deadline = Clock::now() + std::chrono::milliseconds(kTimeoutMilliseconds);
				return true;
			}

			void Tick(IGameClientListener* pNearby, double deltaSeconds) noexcept override
			{
				if (!m_upClient)
				{
					return;
				}
				if ((m_phase == ELoginPhase::Connecting || m_phase == ELoginPhase::Waiting) && Clock::now() >= m_deadline)
				{
					fail();
					return;
				}
				m_upClient->m_pNearby = pNearby;
				m_upClient->StepSkills(deltaSeconds);
				m_upClient->Tick();
				m_upClient->StepApproach();
				m_upClient->StepRevive();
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
					m_phase = ELoginPhase::Waiting;
					break;
				case State::Rejected:
					m_phase = ELoginPhase::Rejected;
					break;
				case State::Accepted:
					m_phase = ELoginPhase::Accepted;
					break;
				}
			}

			bool IsEntryRejected() const noexcept override
			{
				return m_upClient && m_upClient->GetWorldEntry().GetState() == GameClientLib::CWorldEntryState::EState::Rejected;
			}
			bool GetApprovedWorld(unsigned int& outMapId, unsigned long long& outInstanceId) const noexcept override
			{
				if (!m_upClient)
				{
					return false;
				}
				const auto& world = m_upClient->GetWorldEntry();
				// 로딩 응답을 주고받은 뒤에도 거절되거나 정리되기 전까지 승인은 유효하다.
				using State = GameClientLib::CWorldEntryState::EState;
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
				return m_upClient && m_upClient->GetWorldEntry().GetSelfSpawn(outId, outX, outY);
			}
			bool ConfigureMovement(unsigned int mapId) noexcept override
			{
				if (!m_upClient || !g_upGameData)
				{
					return false;
				}
				const auto& world = m_upClient->GetWorldEntry();
				if (world.GetState() != GameClientLib::CWorldEntryState::EState::Loading || mapId != world.GetMapId())
				{
					return false;
				}
				return m_upClient->ConfigureWorldMovement();
			}
			bool ConfigureApproach(double marginCm, double holdIntervalSeconds) noexcept override
			{
				if (!std::isfinite(marginCm) || marginCm < 0 || !std::isfinite(holdIntervalSeconds) || holdIntervalSeconds <= 0)
				{
					return false;
				}
				m_approachMarginCm = marginCm;
				m_approachHoldIntervalSeconds = holdIntervalSeconds;
				if (m_upClient)
				{
					m_upClient->SetApproach(m_approachMarginCm, m_approachHoldIntervalSeconds);
				}
				return true;
			}
			bool RequestSkillOrApproach(IGameClientListener* nearby, unsigned int skill, unsigned long long target) noexcept override
			{
				if (!m_upClient)
				{
					return false;
				}
				auto* previous = m_upClient->m_pNearby;
				m_upClient->m_pNearby = nearby;
				const bool accepted = m_upClient->RequestSkillOrApproach(skill, target);
				m_upClient->m_pNearby = previous;
				return accepted;
			}
			void CancelApproach() noexcept override
			{
				if (m_upClient)
				{
					m_upClient->CancelApproach();
				}
			}
			bool GetApproachTarget(unsigned long long& target) const noexcept override
			{
				return m_upClient && m_upClient->GetApproachTarget(target);
			}
			bool StartSelfMove(double x, double y, bool isHeld) noexcept override
			{
				return m_upClient && m_upClient->StartSelfMove(x, y, isHeld);
			}
			bool RequestSkill(IGameClientListener* nearby, unsigned int skill, unsigned long long target, int aimX,
				int aimY) noexcept override
			{
				if (!m_upClient) return false;
				m_upClient->m_pNearby = nearby;
				const bool sent = m_upClient->RequestSkill(skill, target, aimX, aimY);
				m_upClient->m_pNearby = nullptr;
				return sent;
			}
			bool FindSkillTarget(unsigned int skill, double x, double y, unsigned long long& target) const noexcept override
			{
				return m_upClient && m_upClient->FindSkillTarget(skill, x, y, target);
			}
			bool GetSelfCastProgress(double& outFraction) const noexcept override
			{
				return m_upClient && m_upClient->GetSelfCastProgress(outFraction);
			}
			bool GetSkillCooldown(unsigned int skill, double& remain, double& total) const noexcept override
			{
				return m_upClient && m_upClient->GetSkillCooldown(skill, remain, total);
			}
			bool IsMoveLocked() const noexcept override { return m_upClient && m_upClient->IsMoveLocked(); }
			bool GetSelfHp(unsigned int& outHp, unsigned int& outMaxHp) const noexcept override
			{
				// 입장 완료 전에 받은 수치와 떠나는 맵의 체력은 화면에 넘기지 않는다.
				if (!m_upClient || m_upClient->GetWorldEntry().GetState() != CWorldEntryState::EState::Completed ||
					m_upClient->GetSelfMaxHp() == 0)
				{
					return false;
				}
				outHp = m_upClient->GetSelfHp();
				outMaxHp = m_upClient->GetSelfMaxHp();
				return true;
			}
			bool GetReviveState(unsigned int& outTownSeconds, unsigned int& outAutoSeconds, bool& outIsPending) const noexcept override
			{
				if (!m_upClient || !m_upClient->IsSelfDead())
				{
					return false;
				}
				m_upClient->GetReviveRemainingSeconds(outTownSeconds, outAutoSeconds);
				outIsPending = m_upClient->IsRevivePending();
				return true;
			}
			bool RequestRevive(bool useItem) noexcept override
			{
				return m_upClient && m_upClient->RequestRevive(useItem);
			}
			bool GetObservedHp(unsigned long long id, unsigned int& hp, unsigned int& maxHp) const noexcept override
			{
				if (!m_upClient) return false;
				const auto& objects = m_upClient->GetObservedObjects();
				const auto it = objects.find(id);
				if (it == objects.end() || it->second.m_objectType != GameData::EObjectType::Monster) return false;
				hp = it->second.m_hp;
				maxHp = it->second.m_maxHp;
				return true;
			}
			bool StopSelfMove() noexcept override
			{
				return m_upClient && m_upClient->StopSelfMove();
			}
			void StepMovement(IGameClientListener* pNearby, double deltaSeconds) noexcept override
			{
				if (!m_upClient)
				{
					return;
				}
				m_upClient->StepSelfMovement(deltaSeconds);
				m_upClient->m_pNearby = pNearby;
				m_upClient->StepNearbyMovement(deltaSeconds);
				m_upClient->m_pNearby = nullptr;
			}
			unsigned long long GetPendingMoveCount() const noexcept override
			{
				return m_upClient ? m_upClient->GetPendingMoveCount() : 0;
			}
			bool GetSelfPathPoint(unsigned int index, double& outX, double& outY) const noexcept override
			{
				if (!m_upClient || !m_upClient->GetSelfMovement())
				{
					return false;
				}
				const auto& path = m_upClient->GetSelfMovement()->GetPath();
				if (index >= path.size())
				{
					return false;
				}
				outX = path[index].m_xCm;
				outY = path[index].m_yCm;
				return true;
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
			bool RequestWorldMoveCompletion() noexcept override
			{
				return m_upClient && m_upClient->RequestWorldMoveCompletion();
			}
			bool RequestWorldMove(unsigned int mapId) noexcept override
			{
				return m_upClient && m_upClient->RequestWorldMove(mapId);
			}
			bool IsWorldMovePending() const noexcept override
			{
				return m_upClient && m_upClient->GetWorldEntry().IsMovePending();
			}
			ELoginPhase GetLoginPhase() const noexcept override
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
				// Stop은 세션이 모두 정리될 때까지 기다리므로 종료 이벤트가 메일박스에 있다.
				// 그 이벤트를 꺼내야 메일박스가 지워진다. 화면 훅은 빌려 둔 것이 없어 불리지 않는다.
				while (m_upClient && m_upClient->IsActive())
				{
					m_upClient->Tick();
				}
				m_upClient.reset();
			}
			bool fail() noexcept
			{
				close();
				m_phase = ELoginPhase::Failed;
				return false;
			}

		private:
			ClientNetworkLib::CClientManager m_network;
			double m_approachMarginCm{};
			double m_approachHoldIntervalSeconds{};
			std::unique_ptr<CSessionPacketClient> m_upClient;
			std::string m_ip;
			unsigned short m_port;
			ELoginPhase m_phase = ELoginPhase::Idle;
			Clock::time_point m_deadline{};
		};
	}

	bool LoadGameData(const wchar_t* pClientDataRoot) noexcept
	{
		if (g_upGameData)
		{
			return true;
		}
		if (pClientDataRoot == nullptr || *pClientDataRoot == 0)
		{
			return false;
		}
		try
		{
			g_upGameData = GameData::Client::CGameDataTables::Load(pClientDataRoot);
		}
		catch (const std::exception&)
		{
			return false;
		}
		return g_upGameData != nullptr;
	}

	void UnloadGameData() noexcept
	{
		g_upGameData.reset();
	}

	void SetLanguage(ELanguage language) noexcept
	{
		g_language = language;
	}

	ELanguage GetLanguage() noexcept
	{
		return g_language;
	}

	bool GetText(unsigned int stringId, const char*& outpText) noexcept
	{
		const auto* pText = GameData::Client::Localization::CStringTable::FindText(stringId, g_language);
		if (pText == nullptr)
		{
			return false;
		}
		outpText = pText->c_str();
		return true;
	}

	bool GetServer(unsigned int index, unsigned int& outServerId, const char*& outpName, const char*& outpIp,
		unsigned short& outPort) noexcept
	{
		const auto* pRows = GameData::Client::ServerList::CServerTable::GetOrderedRows();
		if (pRows == nullptr || index >= pRows->size())
		{
			return false;
		}
		const auto& row = *(*pRows)[index];
		// 테이블 검증이 이름 키가 있는 행을 가리키는지 확인했다.
		if (!GetText(row.GetNameStringId(), outpName))
		{
			return false;
		}
		outServerId = row.GetServerId();
		outpIp = row.GetIp().c_str();
		outPort = static_cast<unsigned short>(row.GetPort());	// 테이블이 1~65535로 제한한다.
		return true;
	}

	bool GetMapLevel(unsigned int mapId, const char*& outpLevelAssetPath) noexcept
	{
		const auto* pMap = GameData::Client::World::CMapTable::Find(mapId);
		if (pMap == nullptr)
		{
			return false;
		}
		outpLevelAssetPath = pMap->GetLevelAssetPath().c_str();
		return true;
	}

	bool GetSkill(unsigned int skill, unsigned int& name, unsigned int& cooldownMs, unsigned int& castMs, unsigned int& projectileRadius) noexcept
	{
		const auto* row = GameData::Client::Skill::CSkillTable::Find(skill);
		if (!row) return false;
		name = row->GetNameStringId();
		cooldownMs = row->GetCooldownMs();
		castMs = row->GetCastTimeMs();
		projectileRadius = row->GetProjectileRadiusCm();
		return true;
	}

	bool GetSkillArea(unsigned int skill, double x, double y, double aimX, double aimY, SSkillArea& out) noexcept
	{
		const auto* row = GameData::Client::Skill::CSkillTable::Find(skill);
		if (!row) return false;
		const auto area = GameData::MakeSkillHitArea(*row, {x, y}, {aimX, aimY});
		if (!area) return false;
		EAreaShape shape;
		switch (area->m_shape)
		{
		case GameCoreLib::Geometry::EShapeType::Circle: shape = EAreaShape::Circle; break;
		case GameCoreLib::Geometry::EShapeType::Cone: shape = EAreaShape::Cone; break;
		case GameCoreLib::Geometry::EShapeType::Rectangle: shape = EAreaShape::Rectangle; break;
		default: return false;
		}
		out = {shape, area->m_origin.m_xCm, area->m_origin.m_yCm, area->m_direction.m_xCm, area->m_direction.m_yCm,
			area->m_radiusCm, std::atan2(area->m_sinHalf, area->m_cosHalf), area->m_halfWidthCm, area->m_lengthCm};
		return true;
	}

	bool GetEffect(unsigned int effectId, SEffect& out) noexcept
	{
		const auto* row = GameData::Client::Effect::CEffectTable::Find(effectId);
		if (!row)
		{
			return false;
		}
		const auto& beamEndParam = row->GetBeamEndParam();
		out = {row->GetAssetPath().c_str(), row->GetOffsetZCm(), row->GetScaleX(), row->GetScaleY(), row->GetScaleZ(), row->GetPlaybackRate(),
			row->GetDisplayMs(), row->GetArtRadiusCm(), row->GetArtLengthCm(), row->GetArtWidthCm(),
			beamEndParam.has_value() ? beamEndParam->c_str() : nullptr};
		return true;
	}

	bool GetSkillEffects(unsigned int skill, unsigned int& castEffectId, unsigned int& activateEffectId,
		unsigned int& objectEffectId, const char*& objectMaterialAssetPath) noexcept
	{
		const auto* row = GameData::Client::Skill::CSkillTable::Find(skill);
		if (!row)
		{
			return false;
		}
		castEffectId = row->GetCastEffectId().value_or(0);
		activateEffectId = row->GetActivateEffectId().value_or(0);
		objectEffectId = row->GetObjectEffectId().value_or(0);
		const auto& materialPath = row->GetObjectMaterialAssetPath();
		objectMaterialAssetPath = materialPath.has_value() ? materialPath->c_str() : nullptr;
		return true;
	}

	void VisitSkillAssetPaths(void (*visit)(const char* assetPath, void* context), void* context) noexcept
	{
		for (const auto* pPaths : {GameData::Client::Effect::CEffectTable::GetAssetPaths(), GameData::Client::Skill::CSkillTable::GetObjectMaterialAssetPaths()})
		{
			if (!pPaths)
			{
				continue;
			}
			for (const std::string* pPath : *pPaths)
			{
				visit(pPath->c_str(), context);
			}
		}
	}

	bool GetMonster(unsigned int monsterId, unsigned int& outNameStringId, const char*& outpMeshAssetPath,
		unsigned int& outScalePercent) noexcept
	{
		const auto* pMonster = GameData::Client::Monster::CMonsterTable::Find(monsterId);
		if (pMonster == nullptr)
		{
			return false;
		}
		outNameStringId = pMonster->GetNameStringId();
		const auto& meshPath = pMonster->GetMeshAssetPath();
		outpMeshAssetPath = meshPath.has_value() ? meshPath->c_str() : nullptr;
		outScalePercent = pMonster->GetScalePercent();
		return true;
	}

	IGameClient* CreateGameClient(const char* pIp, unsigned short port) noexcept
	{
		if (pIp == nullptr || *pIp == 0 || port == 0)
		{
			return nullptr;
		}
		try
		{
			return new CGameClientSession(pIp, port);
		}
		catch (const std::bad_alloc&)
		{
			return nullptr;
		}
	}

	void DestroyGameClient(IGameClient* pClient) noexcept
	{
		delete pClient;
	}
}
