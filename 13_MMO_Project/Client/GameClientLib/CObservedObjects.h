#pragma once

namespace GameClientLib
{
	struct SObservedObject
	{
		GameData::EObjectType m_objectType;
		double m_xCm;
		double m_yCm;
		double m_moveSpeedCmPerSecond{};
		// 아래는 종류별 값이다. 자기 종류가 아닌 값은 비어 있다.
		// - Character: 닉네임
		std::wstring m_nickname;
		// - Monster: Monster 테이블의 키. 이름과 메시는 이 값으로 클라이언트 테이블에서 찾는다.
		std::uint32_t m_monsterId{};
		// - Character, Monster: 체력과 최대 체력. 스폰 통지로 받고, 체력은 NotiSkillHit와 NotiHpChange로 바뀐다.
		std::uint32_t m_hp{};
		std::uint32_t m_maxHp{};
		// - AreaEffect, Projectile: 시전자의 NetEntityId와 Skill 테이블의 키.
		std::uint64_t m_casterId{};
		std::uint32_t m_skillId{};
		// - AreaEffect: 놓을 때의 조준점.
		std::int32_t m_aimXCm{};
		std::int32_t m_aimYCm{};
	};

	// 서버 시야 통지가 보이는 목록과 모순되는 경우. 보이는 목록은 서버 입장·퇴장 통지만으로 만들어지고
	// 한 세션의 패킷 순서는 보장되므로, 월드 입장 뒤에 이 경우가 생기면 서버 시야 처리의 오류다.
	enum class EObservedInconsistency
	{
		DuplicateSpawn,	// 이미 보이는 객체의 NotiSpawn
		UnknownDespawn,	// 보이지 않는 객체의 NotiDespawn
		UnknownMove,	// 보이지 않는 객체의 이동 시작·NotiMoveStop
		UnknownSkillCaster,
		UnknownSkillHit,	// 본인도 보이는 객체도 아닌 대상의 NotiSkillHit
		UnknownHpChange	// 본인도 보이는 객체도 아닌 대상의 NotiHpChange
	};

	class CObservedObjects final
	{
	public:
		const ObservedObjectUMap& GetObjects() const noexcept
		{
			return m_objects;
		}

		// 이동 중이면 지금 걸어가는 점을 반환한다. 거쳐 갈 점이 없으면 목적지다. 바라볼 방향을 구할 때 쓴다.
		std::optional<GameCoreLib::Geometry::SCoord2D> GetNextPoint(std::uint64_t id) const noexcept
		{
			const auto it = m_moving.find(id);
			return it == m_moving.end() || it->second.GetPath().empty() ? std::nullopt : std::optional(it->second.GetPath().front());
		}

		// true + nullptr: 유효한 통지지만 현재 단계에서는 표시하지 않는다.
		bool ApplySpawn(const Game::SObjectData& object, const CWorldEntryState& world, double speedCmPerSecond,
			const SObservedObject*& outApplied) noexcept
		{
			outApplied = nullptr;
			if (!object.m_netEntityId)
			{
				return false;
			}
			const auto objectType = object.m_objectType;
			if (objectType != GameData::EObjectType::Character && objectType != GameData::EObjectType::Monster &&
				objectType != GameData::EObjectType::AreaEffect && objectType != GameData::EObjectType::Projectile)
			{
				return false;
			}
			if (!world.AcceptsNearby())
			{
				return true;
			}
			// ReadFrom이 종류에 맞게 만든 객체에서 값만 복사한다. 패킷은 디스패치가 끝나면 소멸한다.
			// 공통 필드(ID, 좌표, 이동 상태)는 종류와 무관하게 같은 경로로 넣고, 종류별 값만 따로 채운다.
			try
			{
				SObservedObject observed{ object.m_objectType, static_cast<double>(object.m_xCm), static_cast<double>(object.m_yCm),
					speedCmPerSecond };
				if (objectType == GameData::EObjectType::Character)
				{
					const auto& character = static_cast<const Game::SCharacterObjectData&>(object);
					observed.m_nickname = character.m_nickname;
					observed.m_hp = character.m_hp;
					observed.m_maxHp = character.m_maxHp;
				}
				else if (objectType == GameData::EObjectType::Monster)
				{
					const auto& monster = static_cast<const Game::SMonsterObjectData&>(object);
					observed.m_monsterId = monster.m_monsterId;
					observed.m_hp = monster.m_hp;
					observed.m_maxHp = monster.m_maxHp;
				}
				else if (objectType == GameData::EObjectType::AreaEffect)
				{
					const auto& areaEffect = static_cast<const Game::SAreaEffectObjectData&>(object);
					observed.m_casterId = areaEffect.m_casterId;
					observed.m_skillId = areaEffect.m_skillId;
					observed.m_aimXCm = areaEffect.m_aimXCm;
					observed.m_aimYCm = areaEffect.m_aimYCm;
				}
				else
				{
					const auto& projectile = static_cast<const Game::SProjectileObjectData&>(object);
					observed.m_casterId = projectile.m_casterId;
					observed.m_skillId = projectile.m_skillId;
				}
				auto it = m_objects.insert_or_assign(object.m_netEntityId, std::move(observed)).first;
				if (object.m_isMoving && (object.m_xCm != object.m_destXCm || object.m_yCm != object.m_destYCm))
				{
					m_moving[object.m_netEntityId].SetDestination(GameCoreLib::Geometry::ToCoord2D({object.m_destXCm, object.m_destYCm}));
				}
				else
				{
					m_moving.erase(object.m_netEntityId);
				}
				outApplied = &it->second;
				return true;
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
		}

		bool SetHp(std::uint64_t id, std::uint32_t hp) noexcept
		{
			const auto it = m_objects.find(id);
			if (it == m_objects.end()) return false;
			it->second.m_hp = hp;
			return true;
		}

		bool Remove(std::uint64_t netEntityId, const CWorldEntryState& world) noexcept
		{
			if (!world.AcceptsNearby())
			{
				return false;
			}
			m_objects.erase(netEntityId);
			m_moving.erase(netEntityId);
			return true;
		}
		bool ClearIfRejected(const CWorldEntryState& world) noexcept
		{
			if (world.GetState() != CWorldEntryState::EState::Rejected)
			{
				return false;
			}
			Clear();
			return true;
		}
		// 시작 좌표는 서버에서 새 목적지로 방향을 바꾼 자리다. 걷던 길의 앞에 있으면 거기까지 걸어간 뒤 목적지로 간다.
		// 바로 옮기면 모서리에 조금 못 미친 객체가 모서리를 가로질러 보인다.
		bool ApplyMoveStart(const Game::SMoveStartData& move, const CWorldEntryState& world) noexcept
		{
			auto it = m_objects.find(move.m_netEntityId);
			if (!world.AcceptsNearby() || it == m_objects.end())
			{
				return true;
			}
			const auto start = GameCoreLib::Geometry::ToCoord2D({move.m_startXCm, move.m_startYCm});
			const auto destination = GameCoreLib::Geometry::ToCoord2D({move.m_destXCm, move.m_destYCm});
			auto& object = it->second;
			try
			{
				auto& movement = m_moving[it->first];
				if (!canWalkTo(object, movement, start))
				{
					movement.ClearDestination();
					object.m_xCm = start.m_xCm;
					object.m_yCm = start.m_yCm;
				}
				movement.SetDestinationVia({object.m_xCm, object.m_yCm}, start, destination);
				if (!movement.GetDestination())
				{
					m_moving.erase(it->first);
				}
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
			return true;
		}
		void ApplyMoveStop(const Game::SNotiMoveStop& packet, const CWorldEntryState& world) noexcept
		{
			auto it = m_objects.find(packet.m_netEntityId);
			if (!world.AcceptsNearby() || it == m_objects.end())
			{
				return;
			}
			it->second.m_xCm = packet.m_xCm;
			it->second.m_yCm = packet.m_yCm;
			m_moving.erase(it->first);
		}
		// 보이는 객체를 position에 세우고 남은 경로를 지운다.
		void StopAt(std::uint64_t id, GameCoreLib::Geometry::SCoord2D position) noexcept
		{
			auto& object = m_objects.at(id);
			object.m_xCm = position.m_xCm;
			object.m_yCm = position.m_yCm;
			m_moving.erase(id);
		}
		template<typename TOnMoved>
		void Step(double deltaSeconds, TOnMoved&& onMoved) noexcept
		{
			if (!(deltaSeconds > 0))
			{
				return;
			}
			for (auto it = m_moving.begin(); it != m_moving.end(); )
			{
				auto& object = m_objects.at(it->first);
				auto& movement = it->second;
				const auto next = movement.Update({object.m_xCm, object.m_yCm}, object.m_moveSpeedCmPerSecond, deltaSeconds);
				if (next)
				{
					object.m_xCm = next->m_xCm;
					object.m_yCm = next->m_yCm;
					movement.OnPositionCommitted(*next);
					onMoved(it->first, *next);
				}
				if (!movement.GetDestination())
				{
					it = m_moving.erase(it);
				}
				else
				{
					++it;
				}
			}
		}
		void Clear() noexcept
		{
			m_moving.clear();
			m_objects.clear();
		}

	private:
		// 걸어서 따라잡을 수 있는 최대 거리다. 이보다 뒤처졌으면 바로 옮긴다. 걸어서는 멈출 때까지 뒤처진 채로 남는다.
		static constexpr double kMaxWalkDistanceCm = 150.0;

		static bool canWalkTo(const SObservedObject& object, const GameCoreLib::Movement::CMovementComponent& movement,
			GameCoreLib::Geometry::SCoord2D start) noexcept
		{
			// 앞에 있지 않은 자리로 걸으면 뒤로 돌아 걷는 것이 보인다.
			const GameCoreLib::Geometry::SCoord2D position{object.m_xCm, object.m_yCm};
			return movement.IsViaAhead(position, start) && movement.GetDistanceToVia(position, start) <= kMaxWalkDistanceCm;
		}

	private:
		ObservedObjectUMap m_objects;
		MovingObjectUMap m_moving;
	};
}
