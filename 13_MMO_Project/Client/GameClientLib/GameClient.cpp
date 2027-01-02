#include "pch.h"
#include "CClientManager.h"
#include "CClient.h"
#include "GameClient.g.h"
#include "LoginId.h"
#include "Client/GameDataAll.g.h"
#include "Geometry/Shape.h"
#include "Tables/Common/SkillHitArea.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace Game
{
	bool GameClient::RequestLogin(const std::wstring& loginId) noexcept
	{
		if (!IsConnected() || !m_loginState.CanRequest() ||
			!GameClientLib::IsValidLoginId(loginId) || !SendReqLogin(loginId))
		{
			return false;
		}
		m_loginState.OnSubmitted();
		return true;
	}

	bool GameClient::HandleResLogin(const SResLogin& packet) noexcept
	{
		if (!m_loginState.Apply(packet))
		{
			return false;
		}
		if (m_loginState.GetState() != ELoginState::Accepted)
		{
			return true;
		}
		const auto mapId = m_loginState.GetData().m_lastLogoutMap;
		if (!SendReqWorldMove(mapId, 0))
		{
			return false;
		}
		m_worldEntry.OnSubmitted(mapId);
		return true;
	}

	bool GameClient::RequestWorldMove(std::uint32_t mapId) noexcept
	{
		if (!IsConnected() || m_isSelfDead || mapId == 0 || !m_worldEntry.CanRequestMove() || !SendReqWorldMove(mapId, 0))
		{
			return false;
		}
		CancelApproach();
		m_worldEntry.OnMoveSubmitted(mapId);
		return true;
	}

	bool GameClient::HandleResWorldMove(const SResWorldMove& packet) noexcept
	{
		if (!m_worldEntry.Apply(packet))
		{
			return false;
		}
		if (m_worldEntry.GetState() == GameClientLib::CWorldEntryState::EState::Loading)
		{
			clearMapState();
		}
		return true;
	}

	void GameClient::clearMapState() noexcept
	{
		m_skillState.Clear();
		resetSelfMovement();
		m_observedObjects.Clear();
		onObservedClear();
	}

	void GameClient::GetReviveRemainingSeconds(std::uint32_t& outTownSeconds, std::uint32_t& outAutoSeconds) const noexcept
	{
		// 지난 초를 버림하면 버튼을 열기 전 마지막 1초에도 남은 시간은 1이다.
		using Global = GameData::Client::Global::CGlobalKeyTable;
		const auto elapsed = std::chrono::steady_clock::now() - m_reviveTimerStart;
		const auto elapsedSeconds = std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
		const auto townSeconds = Global::GetReviveDelaySeconds();
		const auto autoSeconds = Global::GetAutoReviveSeconds();
		outTownSeconds = elapsedSeconds >= townSeconds ? 0 : townSeconds - static_cast<std::uint32_t>(elapsedSeconds);
		outAutoSeconds = elapsedSeconds >= autoSeconds ? 0 : autoSeconds - static_cast<std::uint32_t>(elapsedSeconds);
	}
	bool GameClient::RequestRevive(bool useItem) noexcept
	{
		if (!IsConnected() || !m_isSelfDead || m_isRevivePending)
		{
			return false;
		}
		const std::chrono::seconds reviveDelay(GameData::Client::Global::CGlobalKeyTable::GetReviveDelaySeconds());
		if (!useItem && std::chrono::steady_clock::now() < m_reviveTimerStart + reviveDelay)
		{
			return false;
		}
		if (!SendReqRevive(useItem ? 1 : 0))
		{
			return false;
		}
		m_isRevivePending = true;
		return true;
	}

	void GameClient::StepRevive() noexcept
	{
		// 살아 있거나 응답을 기다리는 중이면 RequestRevive가 보내지 않는다.
		const std::chrono::seconds autoReviveDelay(GameData::Client::Global::CGlobalKeyTable::GetAutoReviveSeconds());
		if (std::chrono::steady_clock::now() >= m_reviveTimerStart + autoReviveDelay)
		{
			(void)RequestRevive(false);
		}
	}

	bool GameClient::HandleResRevive(const SResRevive& packet) noexcept
	{
		if (!m_isRevivePending)
		{
			return false;
		}
		m_isRevivePending = false;
		if (packet.m_result != GameData::EResultCode::Success)
		{
			// 시간을 처음부터 다시 잰다. 그대로 두면 자동 부활을 거절당할 때마다 바로 다시 요청한다.
			m_reviveTimerStart = std::chrono::steady_clock::now();
			onReviveResponse(packet.m_result);
			return true;
		}

		m_isSelfDead = false;
		// 다른 맵이면 맵 이동을 승인받았을 때와 같이 로딩부터 하고, 체력과 좌표는 입장하면서 받는다.
		// 같은 맵이면 받은 좌표에 선다. 체력은 이 응답보다 먼저 온 NotiHpChange로 받았다.
		if (packet.m_instanceId != m_worldEntry.GetInstanceId())
		{
			m_worldEntry.StartLoading(packet.m_mapId, packet.m_instanceId);
			clearMapState();
		}
		else
		{
			m_selfMovement->StopAt(GameCoreLib::Geometry::ToCoord2D({packet.m_xCm, packet.m_yCm}));
		}
		onReviveResponse(packet.m_result);
		return true;
	}

	bool GameClient::RequestWorldMoveCompletion() noexcept
	{
		if (!IsConnected() || m_worldEntry.GetState() != GameClientLib::CWorldEntryState::EState::Loading || !SendReqWorldMoveCompletion())
		{
			return false;
		}
		m_worldEntry.OnCompletionSubmitted();
		return true;
	}

	bool GameClient::HandleNotiMyCharacterStatus(const SNotiMyCharacterStatus& packet) noexcept
	{
		m_selfHp = packet.m_hp;
		m_selfMaxHp = packet.m_maxHp;
		return true;
	}

	bool GameClient::HandleResWorldMoveCompletion(const SResWorldMoveCompletion& packet) noexcept
	{
		if (!m_worldEntry.ApplyCompletion(packet))
		{
			return false;
		}
		if (!m_selfMovement && m_characterMoveSpeedCmPerSecond > 0 &&
			m_worldEntry.GetState() == GameClientLib::CWorldEntryState::EState::Completed)
		{
			m_selfMovement.emplace(GameCoreLib::Geometry::ToCoord2D({packet.m_spawnXCm, packet.m_spawnYCm}),
				m_characterMoveSpeedCmPerSecond);
		}
		if (m_observedObjects.ClearIfRejected(m_worldEntry))
		{
			resetSelfMovement();
			onObservedClear();
		}
		return true;
	}

	bool GameClient::HandleNotiSpawn(const SNotiSpawn& packet) noexcept
	{
		return applySpawn(*packet.m_upObject);
	}

	bool GameClient::HandleNotiSpawnList(const SNotiSpawnList& packet) noexcept
	{
		for (const auto& upObject : packet.m_objects)
		{
			if (!applySpawn(*upObject))
			{
				return false;
			}
		}
		return true;
	}

	bool GameClient::applySpawn(const SObjectData& object) noexcept
	{
		const bool isVisible = GetObservedObjects().contains(object.m_netEntityId);
		const GameClientLib::SObservedObject* pApplied = nullptr;
		double speed = 0;
		if (m_worldEntry.AcceptsNearby())
		{
			if (object.m_objectType == GameData::EObjectType::Character)
			{
				speed = m_characterMoveSpeedCmPerSecond;
			}
			else if (object.m_objectType == GameData::EObjectType::Monster)
			{
				// Monster 표에 없는 몬스터는 속도를 모르므로 제자리에 둔다. UE는 임시 메시로 표시하고 경고를 남긴다.
				const auto* pMonster = GameData::Client::Monster::CMonsterTable::Find(static_cast<const SMonsterObjectData&>(object).m_monsterId);
				if (pMonster != nullptr)
				{
					speed = pMonster->GetMoveSpeedCmPerSec();
				}
			}
			else if (object.m_objectType == GameData::EObjectType::AreaEffect)
			{
				const auto& area = static_cast<const SAreaEffectObjectData&>(object);
				const auto* skill = GameData::Client::Skill::CSkillTable::Find(area.m_skillId);
				if (!area.m_casterId || area.m_isMoving || !skill ||
					skill->GetSkillObjectType() != GameData::EObjectType::AreaEffect)
				{
					return false;
				}
			}
			else if (object.m_objectType == GameData::EObjectType::Projectile)
			{
				const auto& projectile = static_cast<const SProjectileObjectData&>(object);
				const auto* skill = GameData::Client::Skill::CSkillTable::Find(projectile.m_skillId);
				if (!projectile.m_casterId || !skill || skill->GetSkillObjectType() != GameData::EObjectType::Projectile)
				{
					return false;
				}
				speed = skill->GetProjectileSpeedCmPerSec();
			}
		}
		if (!m_observedObjects.ApplySpawn(object, m_worldEntry, speed, pApplied))
		{
			return false;
		}
		if (pApplied)
		{
			onObservedSpawn(object.m_netEntityId, *pApplied);
			if (isVisible)
			{
				onObservedInconsistency(GameClientLib::EObservedInconsistency::DuplicateSpawn, object.m_netEntityId);
			}
		}
		return true;
	}

	bool GameClient::HandleNotiDespawn(const SNotiDespawn& packet) noexcept
	{
		applyDespawn(packet.m_netEntityId);
		return true;
	}

	bool GameClient::HandleNotiDespawnList(const SNotiDespawnList& packet) noexcept
	{
		for (const auto netEntityId : packet.m_netEntityIds)
		{
			applyDespawn(netEntityId);
		}
		return true;
	}

	void GameClient::applyDespawn(std::uint64_t netEntityId) noexcept
	{
		const bool isVisible = GetObservedObjects().contains(netEntityId);
		if (m_observedObjects.Remove(netEntityId, m_worldEntry))
		{
			onObservedDespawn(netEntityId);
			if (!isVisible)
			{
				onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownDespawn, netEntityId);
			}
		}
	}

	bool GameClient::ConfigureWorldMovement(double speedCmPerSecond, const GameCoreLib::Navigation::CNavMesh& navMesh) noexcept
	{
		if (m_worldEntry.GetState() != GameClientLib::CWorldEntryState::EState::Loading || !std::isfinite(speedCmPerSecond) ||
			speedCmPerSecond <= 0)
		{
			return false;
		}
		m_characterMoveSpeedCmPerSecond = speedCmPerSecond;
		m_pNavMesh = &navMesh;
		return true;
	}

	bool GameClient::ConfigureWorldMovement() noexcept
	{
		namespace Data = GameData::Client;
		const auto *pStats = Data::Player::CCharacterBaseStatsTable::FindDefault();
		const auto *pNavMesh = Data::World::CMapTable::FindNavMesh(m_worldEntry.GetMapId());
		if (pStats == nullptr || pNavMesh == nullptr)
		{
			return false;
		}

		return ConfigureWorldMovement(pStats->GetMoveSpeedCmPerSecond(), *pNavMesh);
	}

	bool GameClient::StartSelfMove(double x, double y, bool isHeld) noexcept
	{
		CancelApproach();
		return startSelfMove(x, y, isHeld);
	}
	bool GameClient::startSelfMove(double x, double y, bool isHeld) noexcept
	{
		if (m_isSelfDead || m_skillState.IsMoveLocked() || (isHeld && m_pendingMoves != 0))
		{
			return false;
		}
		if (!m_selfMovement || !IsConnected() || m_worldEntry.IsMovePending() || !std::isfinite(x) || !std::isfinite(y))
		{
			return false;
		}
		// 경로를 구한 점과 서버에 알리는 점이 같아야 서버도 같은 구간을 본다.
		const auto start = m_pNavMesh->ProjectPoint(m_selfMovement->GetPosition());
		const auto destination = m_pNavMesh->ProjectPoint({x, y});
		auto path = m_pNavMesh->FindPath(start, destination);
		if (!requestMoveStart(start, path.front()))
		{
			return false;
		}
		m_lastMoveDestination = destination;
		// 서버에 알린 점에서 출발해야 서버와 같은 직선 위를 걷는다.
		m_selfMovement->SetPosition(start);
		m_selfMovement->SetPath(std::move(path));
		return true;
	}

	bool GameClient::requestMoveStart(GameCoreLib::Geometry::SCoord2D start, GameCoreLib::Geometry::SCoord2D destination) noexcept
	{
		const auto to = GameCoreLib::Geometry::RoundToCm(destination);
		const auto from = GameCoreLib::Geometry::RoundToCm(start);
		if (!SendReqMoveStart(to.m_xCm, to.m_yCm, from.m_xCm, from.m_yCm))
		{
			return false;
		}
		++m_pendingMoves;
		onMoveStartRequested();
		return true;
	}

	GameClientLib::EMovementStep GameClient::StepSelfMovement(double deltaSeconds) noexcept
	{
		if (!m_selfMovement)
		{
			return GameClientLib::EMovementStep::Idle;
		}
		const auto step = m_selfMovement->Step(deltaSeconds);
		if (step != GameClientLib::EMovementStep::ReachedCorner)
		{
			return step;
		}
		// 맵 이동의 응답을 기다리는 동안에는 다음 구간을 보내지 않는다. 서버 캐릭터도 이 점에서 멈추므로 여기서 이동을 끝낸다.
		const auto corner = m_selfMovement->GetPosition();
		if (m_worldEntry.IsMovePending() || !requestMoveStart(corner, *m_selfMovement->GetDestination()))
		{
			m_selfMovement->StopAt(corner);
			m_lastMoveDestination.reset();
			return GameClientLib::EMovementStep::Interrupted;
		}
		return GameClientLib::EMovementStep::Moving;
	}

	bool GameClient::StopSelfMove() noexcept
	{
		CancelApproach();
		if (m_isSelfDead || !m_selfMovement || !IsConnected() || m_worldEntry.IsMovePending())
		{
			return false;
		}
		// 이동 시작과 같이 땅 위의 정수 점을 알린다. 벽 옆에서 반올림하면 땅 밖으로 나가 서버가 막힌 자리로 본다.
		const auto stop = m_pNavMesh->ProjectPoint(m_selfMovement->GetPosition());
		const auto position = GameCoreLib::Geometry::RoundToCm(stop);
		if (!SendReqMoveStop(position.m_xCm, position.m_yCm))
		{
			return false;
		}
		m_selfMovement->StopAt(stop);
		m_lastMoveDestination.reset();
		++m_pendingMoves;
		return true;
	}

	bool GameClient::HandleResMoveStart(const SResMoveStart& packet) noexcept
	{
		if (m_pendingMoves)
		{
			--m_pendingMoves;
			if (packet.m_result == GameData::EResultCode::Rejected && m_pendingMoves == 0 && m_selfMovement)
			{
				CancelApproach();
				m_selfMovement->StopAt(m_selfMovement->GetPosition());
				m_lastMoveDestination.reset();
			}
		}
		onMoveStartResponse(packet.m_result);
		return true;
	}

	bool GameClient::HandleNotiMoveStartList(const SNotiMoveStartList& packet) noexcept
	{
		// 섹터를 보는 플레이어가 모두 같은 패킷을 받으므로 내 이동도 들어 있다. 내 캐릭터는 요청할 때 이미 움직이기 시작했다.
		std::uint64_t selfId{};
		int x{};
		int y{};
		(void)m_worldEntry.GetSelfSpawn(selfId, x, y);
		for (const auto& move : packet.m_moves)
		{
			if (move.m_netEntityId != selfId && !applyMoveStart(move))
			{
				return false;
			}
		}
		return true;
	}

	bool GameClient::applyMoveStart(const SMoveStartData& move) noexcept
	{
		const auto simulated = findObservedPosition(move.m_netEntityId);
		if (!m_observedObjects.ApplyMoveStart(move, m_worldEntry))
		{
			return false;
		}
		if (!m_worldEntry.AcceptsNearby())
		{
			return true;
		}
		if (!simulated)
		{
			onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownMove, move.m_netEntityId);
			return true;
		}
		// 시작 좌표까지 걸어가면 좌표가 그대로라 보정이 아니다.
		const auto applied = *findObservedPosition(move.m_netEntityId);
		onObservedPosition(move.m_netEntityId, applied.m_xCm, applied.m_yCm, applied != *simulated);
		onObservedCorrection(move.m_netEntityId, *simulated, GameCoreLib::Geometry::ToCoord2D({move.m_startXCm, move.m_startYCm}), false);
		return true;
	}

	bool GameClient::HandleResMoveStop(const SResMoveStop& packet) noexcept
	{
		if (m_pendingMoves)
		{
			--m_pendingMoves;
		}
		onMoveStopResponse(packet.m_result);
		return true;
	}

	bool GameClient::HandleNotiMoveStop(const SNotiMoveStop& packet) noexcept
	{
		const auto simulated = findObservedPosition(packet.m_netEntityId);
		m_observedObjects.ApplyMoveStop(packet, m_worldEntry);
		if (!m_worldEntry.AcceptsNearby())
		{
			return true;
		}
		if (!simulated)
		{
			onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownMove, packet.m_netEntityId);
			return true;
		}
		const auto applied = *findObservedPosition(packet.m_netEntityId);
		onObservedPosition(packet.m_netEntityId, applied.m_xCm, applied.m_yCm, applied != *simulated);
		onObservedCorrection(packet.m_netEntityId, *simulated, GameCoreLib::Geometry::ToCoord2D({packet.m_xCm, packet.m_yCm}), true);
		return true;
	}

	bool GameClient::HandleNotiMoveSync(const SNotiMoveSync& packet) noexcept
	{
		std::uint64_t id{};
		int x{};
		int y{};
		if (!m_selfMovement || !m_worldEntry.GetSelfSpawn(id, x, y) || packet.m_netEntityId != id)
		{
			return true;
		}
		const auto before = m_selfMovement->GetPosition();
		const auto synced = GameCoreLib::Geometry::ToCoord2D({packet.m_xCm, packet.m_yCm});
		const bool isApplied = m_pendingMoves == 1;
		if (isApplied)
		{
			// 걷는 중이면 보정된 자리에서 가던 길을 계속 가고, 이미 도착했으면 목적지까지 다시 간다.
			m_selfMovement->SetPosition(synced);
			if (!m_selfMovement->GetDestination() && m_lastMoveDestination)
			{
				m_selfMovement->SetPath({*m_lastMoveDestination});
			}
		}
		onSelfMoveSync(before, synced, isApplied);
		return true;
	}

	namespace
	{
		bool SelectAutoTargets(const GameClientLib::ObservedObjectUMap& objects, const GameCoreLib::Geometry::SShape& area,
			std::uint32_t maxTargetCount, std::vector<std::uint64_t>& outTargetIds) noexcept
		{
			try
			{
				// 거리 제곱이 같으면 NetEntityId가 작은 대상을 먼저 고른다.
				std::vector<std::pair<double, std::uint64_t>> candidates;
				for (const auto& [id, object] : objects)
				{
					if (object.m_objectType != GameData::EObjectType::Monster || object.m_hp == 0)
					{
						continue;
					}
					const auto* pMonster = GameData::Client::Monster::CMonsterTable::Find(object.m_monsterId);
					if (!pMonster || !GameCoreLib::Geometry::OverlapsCircle(area, {object.m_xCm, object.m_yCm}, pMonster->GetHitRadiusCm()))
					{
						continue;
					}
					const double dx = object.m_xCm - area.m_origin.m_xCm;
					const double dy = object.m_yCm - area.m_origin.m_yCm;
					candidates.emplace_back(dx * dx + dy * dy, id);
				}
				const auto count = std::min<std::size_t>(maxTargetCount, candidates.size());
				std::partial_sort(candidates.begin(), candidates.begin() + count, candidates.end());
				outTargetIds.reserve(count);
				for (std::size_t i = 0; i < count; ++i)
				{
					outTargetIds.push_back(candidates[i].second);
				}
				return true;
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
		}

		bool IsLiveMonsterInRange(const GameClientLib::SObservedObject& object, GameCoreLib::Geometry::SCoord2D origin, double range,
			double marginCm = 0) noexcept
		{
			if (object.m_objectType != GameData::EObjectType::Monster || object.m_hp == 0)
			{
				return false;
			}
			const auto* pMonster = GameData::Client::Monster::CMonsterTable::Find(object.m_monsterId);
			return pMonster && GameCoreLib::Geometry::IsInCircle(origin, (std::max)(0., range + pMonster->GetHitRadiusCm() - marginCm),
				{object.m_xCm, object.m_yCm}, 0);
		}
	}

	bool GameClient::FindSkillTarget(std::uint32_t skillId, double aimX, double aimY, std::uint64_t& outTargetId) const noexcept
	{
		const auto* pSkill = GameData::Client::Skill::CSkillTable::Find(skillId);
		if (!m_selfMovement || !pSkill || pSkill->GetTargeting() != GameData::SkillTargeting::Target)
		{
			return false;
		}
		const auto origin = m_selfMovement->GetPosition();
		double best = std::numeric_limits<double>::infinity();
		outTargetId = 0;
		for (const auto& [id, object] : GetObservedObjects())
		{
			if (!IsLiveMonsterInRange(object, origin, pSkill->GetCastRangeCm()))
			{
				continue;
			}
			const double distance = GameCoreLib::Geometry::GetDistance({object.m_xCm, object.m_yCm}, {aimX, aimY});
			if (distance < best || (distance == best && id < outTargetId))
			{
				best = distance;
				outTargetId = id;
			}
		}
		return outTargetId != 0;
	}

	bool GameClient::GetSkillCooldown(std::uint32_t skillId, double& outRemain, double& outTotal) const noexcept
	{
		const auto* pSkill = GameData::Client::Skill::CSkillTable::Find(skillId);
		if (!pSkill)
		{
			return false;
		}
		outRemain = m_skillState.GetRemainingCooldownMs(skillId) / 1000.;
		outTotal = pSkill->GetCooldownMs() / 1000.;
		return true;
	}

	void GameClient::SetApproach(double marginCm, double holdIntervalSeconds) noexcept
	{
		m_approachMarginCm = marginCm;
		m_approachHoldIntervalSeconds = holdIntervalSeconds;
	}
	void GameClient::CancelApproach() noexcept
	{
		m_approach.reset();
	}
	bool GameClient::GetApproachTarget(std::uint64_t& outTargetId) const noexcept
	{
		if (!m_approach || !IsConnected())
		{
			return false;
		}
		outTargetId = m_approach->m_targetId;
		return true;
	}
	bool GameClient::RequestSkillOrApproach(std::uint32_t skillId, std::uint64_t targetId) noexcept
	{
		if (m_approach && m_approach->m_skillId == skillId && m_approach->m_targetId == targetId)
		{
			return IsConnected();
		}
		CancelApproach();
		return updateApproach(skillId, targetId, true);
	}
	void GameClient::StepApproach() noexcept
	{
		// 이번 수신에서 대상이 죽거나 이동이 거절되었으면 자동 사용보다 먼저 반영한다.
		if (m_approach)
		{
			updateApproach(m_approach->m_skillId, m_approach->m_targetId, false);
		}
	}
	bool GameClient::updateApproach(std::uint32_t skillId, std::uint64_t targetId, bool isStarting) noexcept
	{
		const auto* pSkill = GameData::Client::Skill::CSkillTable::Find(skillId);
		if (!IsConnected() || !m_selfMovement || m_worldEntry.IsMovePending() ||
			!pSkill || pSkill->GetTargeting() != GameData::SkillTargeting::Target || !m_skillState.CanUse(skillId))
		{
			CancelApproach();
			return false;
		}
		const auto& objects = GetObservedObjects();
		const auto it = objects.find(targetId);
		if (it == objects.end() || it->second.m_objectType != GameData::EObjectType::Monster || !it->second.m_hp ||
			!GameData::Client::Monster::CMonsterTable::Find(it->second.m_monsterId))
		{
			if (!isStarting)
			{
				StopSelfMove();
			}
			return false;
		}
		// 접근 이동의 응답을 받기 전에는 예측 위치로 사거리를 판정하지 않는다. 승인 전에 스킬을 보내면 이동이 거절돼도 되돌릴 수 없다.
		// 거절되면 HandleResMoveStart가 접근을 취소한다.
		if (!isStarting && m_pendingMoves != 0)
		{
			return true;
		}
		const auto& target = it->second;
		if (IsLiveMonsterInRange(target, m_selfMovement->GetPosition(), pSkill->GetCastRangeCm(), m_approachMarginCm))
		{
			// 접근 중 정지 송신이 실패하면 서버에서 계속 이동할 수 있으므로 스킬 요청도 보내지 않는다.
			return (isStarting || StopSelfMove()) && RequestSkill(skillId, targetId, 0, 0);
		}
		if (!isStarting)
		{
			if (m_approach->m_refreshRemainingSeconds > 0)
			{
				return true;
			}
			const auto destination = m_pNavMesh->ProjectPoint({target.m_xCm, target.m_yCm});
			if (m_lastMoveDestination && m_lastMoveDestination->m_xCm == destination.m_xCm &&
				m_lastMoveDestination->m_yCm == destination.m_yCm)
			{
				return true;
			}
		}
		if (!startSelfMove(target.m_xCm, target.m_yCm, !isStarting))
		{
			CancelApproach();
			return false;
		}
		m_approach = SApproach{skillId, targetId, m_approachHoldIntervalSeconds};
		return true;
	}

	bool GameClient::RequestSkill(std::uint32_t skillId, std::uint64_t targetId, int aimXCm, int aimYCm) noexcept
	{
		CancelApproach();
		if (m_isSelfDead || m_worldEntry.GetState() != GameClientLib::CWorldEntryState::EState::Completed || m_worldEntry.IsMovePending() ||
			!m_selfMovement || !m_skillState.CanUse(skillId))
		{
			return false;
		}
		const auto* skill = GameData::Client::Skill::CSkillTable::Find(skillId);
		if (!skill)
		{
			return false;
		}
		const auto origin = m_selfMovement->GetPosition();
		auto aim = GameCoreLib::Geometry::ToCoord2D({aimXCm, aimYCm});
		std::vector<std::uint64_t> targetIds;
		const auto& objects = GetObservedObjects();
		switch (skill->GetTargeting())
		{
		case GameData::SkillTargeting::Target:
		{
			const auto it = objects.find(targetId);
			if (it == objects.end() || !IsLiveMonsterInRange(it->second, origin, skill->GetCastRangeCm()))
			{
				return false;
			}
			aim = {it->second.m_xCm, it->second.m_yCm};
			break;
		}
		case GameData::SkillTargeting::AutoTarget:
		{
			const auto area = GameData::MakeSkillHitArea(*skill, origin, aim);
			if (!area || !SelectAutoTargets(objects, *area, skill->GetMaxTargetCount(), targetIds))
			{
				return false;
			}
			targetId = 0;
			break;
		}
		case GameData::SkillTargeting::NonTarget:
		{
			if (skill->GetSkillObjectType() == GameData::EObjectType::Projectile)
			{
				if (GameCoreLib::Geometry::SIntCoord2D{aimXCm, aimYCm} == GameCoreLib::Geometry::RoundToCm(origin))
				{
					return false;
				}
			}
			else
			{
				if (!GameData::MakeSkillHitArea(*skill, origin, aim))
				{
					return false;
				}
				if (skill->GetAreaAnchor() == GameData::SkillAreaAnchor::Point)
				{
					if (!GameCoreLib::Geometry::IsInCircle(origin, skill->GetCastRangeCm(), aim, 0))
					{
						return false;
					}
				}
				else if (skill->GetAreaShape() == GameData::SkillAreaShape::Circle)
				{
					aim = origin;
				}
			}
			targetId = 0;
			break;
		}
		default:
			return false;
		}

		const auto requestId = m_lastSkillRequestId + 1u;
		if (!m_skillState.TryUseAndSend(*skill, requestId, origin, aim, [&]() noexcept {
			return SendReqSkill(requestId, skillId, targetId, GameCoreLib::Geometry::RoundToCm(aim.m_xCm),
				GameCoreLib::Geometry::RoundToCm(aim.m_yCm), targetIds);
		})) return false;
		m_lastSkillRequestId = requestId;
		if (skill->GetMoveLockMs() != 0)
		{
			m_selfMovement->StopAt(origin);
			m_lastMoveDestination.reset();
		}
		onSelfSkillCast(requestId, skillId, origin, aim);
		if (skill->GetCastTimeMs() == 0) onSelfSkill(skillId, origin, aim);
		return true;
	}

	void GameClient::StepSkills(double deltaSeconds) noexcept
	{
		if (!(deltaSeconds > 0) || !std::isfinite(deltaSeconds)) return;
		if (m_approach)
		{
			m_approach->m_refreshRemainingSeconds = (std::max)(0., m_approach->m_refreshRemainingSeconds - deltaSeconds);
		}
		if (const auto cast = m_skillState.Step(deltaSeconds)) onSelfSkill(cast->m_skillId, cast->m_origin, cast->m_aim);
	}

	bool GameClient::HandleResSkill(const SResSkill& packet) noexcept
	{
		if (!m_worldEntry.AcceptsNearby()) return true;
		m_skillState.SetCastAccepted(packet.m_requestId, packet.m_skillId, packet.m_result == GameData::EResultCode::Success);
		const auto* pSkill = GameData::Client::Skill::CSkillTable::Find(packet.m_skillId);
		m_skillState.OnSkillResponse(packet.m_requestId, packet.m_result == GameData::EResultCode::Success,
			pSkill != nullptr ? pSkill->GetMoveLockMs() : 0);
		if (packet.m_result == GameData::EResultCode::Success)
		{
			const GameCoreLib::Geometry::SCoord2D origin{double(packet.m_originXCm), double(packet.m_originYCm)};
			if (m_selfMovement && m_skillState.IsMoveLockedBy(packet.m_requestId)) m_selfMovement->StopAt(origin);
			if (m_skillState.SetCastOrigin(packet.m_requestId, origin)) onSelfSkillCastOrigin(packet.m_skillId, origin);
		}
		using R = GameData::EResultCode;
		switch (packet.m_result)
		{
		case R::Success:
		case R::UnknownSkill:
		case R::SkillCooldown:
		case R::SkillOutOfRange:
			onSkillResponse(packet.m_result, packet.m_requestId, packet.m_skillId);
			break;
		default:
			onSkillResponse(R::Rejected, packet.m_requestId, packet.m_skillId);
			break;
		}
		return true;
	}

	bool GameClient::HandleNotiSkillCast(const SNotiSkillCast& packet) noexcept
	{
		if (!m_worldEntry.AcceptsNearby()) return true;
		const auto simulated = findObservedPosition(packet.m_casterId);
		if (!simulated)
		{
			onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownSkillCaster, packet.m_casterId);
			return true;
		}
		const GameCoreLib::Geometry::SCoord2D origin{double(packet.m_originXCm), double(packet.m_originYCm)};
		const auto* pSkill = GameData::Client::Skill::CSkillTable::Find(packet.m_skillId);
		if (pSkill != nullptr && pSkill->GetMoveLockMs() > 0)
		{
			// 이동 잠금이 있는 스킬은 서버가 시전자를 이 자리에 세우고 시전한다. 서버에서 먼저 도착해 서 있었으면
			// 정지 통지가 오지 않으므로, 여기서는 아직 걷고 있을 수 있다. 시전을 알리기 전에 세운다.
			m_observedObjects.StopAt(packet.m_casterId, origin);
			onObservedPosition(packet.m_casterId, origin.m_xCm, origin.m_yCm, origin != *simulated);
		}
		onObservedSkillCast(packet.m_casterId, packet.m_skillId, origin, {double(packet.m_aimXCm), double(packet.m_aimYCm)});
		return true;
	}

	bool GameClient::HandleNotiSkill(const SNotiSkill& packet) noexcept
	{
		if (!m_worldEntry.AcceptsNearby()) return true;
		if (!GetObservedObjects().contains(packet.m_casterId))
		{
			onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownSkillCaster, packet.m_casterId);
			return true;
		}
		onObservedSkill(packet.m_casterId, packet.m_skillId, {double(packet.m_originXCm), double(packet.m_originYCm)},
			{double(packet.m_aimXCm), double(packet.m_aimYCm)});
		return true;
	}

	bool GameClient::HandleNotiSkillHit(const SNotiSkillHit& packet) noexcept
	{
		if (!m_worldEntry.AcceptsNearby()) return true;
		for (const auto& hit : packet.m_hits)
		{
			if (!setHp(hit.m_targetId, hit.m_hp))
			{
				onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownSkillHit, hit.m_targetId);
				continue;
			}
			onObservedSkillHit(packet.m_casterId, packet.m_skillId, hit.m_targetId, hit.m_damage, hit.m_hp);
		}
		return true;
	}

	bool GameClient::HandleNotiHpChange(const SNotiHpChange& packet) noexcept
	{
		if (!m_worldEntry.AcceptsNearby())
		{
			return true;
		}
		if (!setHp(packet.m_netEntityId, packet.m_hp))
		{
			onObservedInconsistency(GameClientLib::EObservedInconsistency::UnknownHpChange, packet.m_netEntityId);
			return true;
		}
		onHpChanged(packet.m_netEntityId, packet.m_hp);
		return true;
	}

	// 보이는 객체의 현재(시뮬레이션) 좌표. 이동 통지를 적용하기 전에 읽어 화면 오차 측정에 쓴다.
	std::optional<GameCoreLib::Geometry::SCoord2D> GameClient::findObservedPosition(std::uint64_t id) const noexcept
	{
		const auto& objects = GetObservedObjects();
		const auto it = objects.find(id);
		if (it == objects.end())
		{
			return std::nullopt;
		}
		return GameCoreLib::Geometry::SCoord2D{it->second.m_xCm, it->second.m_yCm};
	}

	bool GameClient::setHp(std::uint64_t id, std::uint32_t hp) noexcept
	{
		// 본인은 스폰 통지를 받지 않아 보이는 객체의 목록에 없다.
		std::uint64_t selfId{};
		int x{};
		int y{};
		if (m_worldEntry.GetSelfSpawn(selfId, x, y) && id == selfId)
		{
			m_selfHp = hp;
			// 여러 번 때리는 스킬에 죽으면 체력 0이 이어서 온다.
			if (hp == 0 && !m_isSelfDead)
			{
				startSelfDeath();
			}
			return true;
		}
		return m_observedObjects.SetHp(id, hp);
	}

	void GameClient::resetSelfMovement() noexcept
	{
		CancelApproach();
		m_selfMovement.reset();
		m_pendingMoves = 0;
		m_lastMoveDestination.reset();
		m_characterMoveSpeedCmPerSecond = 0;
		m_pNavMesh = nullptr;
	}

	// 서버도 이동과 시전을 끝냈다. 걷던 자리에 서므로 서버가 세운 자리와 조금 다를 수 있지만, 죽은 동안에는 좌표를 쓰지 않는다.
	void GameClient::startSelfDeath() noexcept
	{
		m_isSelfDead = true;
		m_reviveTimerStart = std::chrono::steady_clock::now();
		CancelApproach();
		m_skillState.Clear();
		if (m_selfMovement)
		{
			m_selfMovement->StopAt(m_selfMovement->GetPosition());
			m_lastMoveDestination.reset();
		}
		onSelfDeath();
	}

	void GameClient::onDisconnect(bool wasConnected, DWORD error) noexcept
	{
		resetSelfMovement();
		m_selfHp = 0;
		m_selfMaxHp = 0;
		m_isSelfDead = false;
		m_isRevivePending = false;
		m_skillState = {};
		m_lastSkillRequestId = 0;
		m_loginState = {};
		m_worldEntry = {};
		m_observedObjects.Clear();
		onObservedClear();
		onGameDisconnected(wasConnected, error);
	}
}
