#pragma once

namespace Game
{
	struct SObservedObject
	{
		GameData::EObjectType m_objectType;
		double m_xCm;
		double m_yCm;
		// 아래는 종류별 값이다. 자기 종류가 아닌 값은 비어 있다.
		// - Character: 닉네임
		std::wstring m_nickname;
		// - Monster: Monster 테이블의 키. 이름과 메시는 이 값으로 클라이언트 테이블에서 찾는다.
		std::uint32_t m_monsterId{};
	};

	// 서버 시야 통지가 보이는 목록과 모순되는 경우. 보이는 목록은 서버 입장·퇴장 통지만으로 만들어지고
	// 한 세션의 패킷 순서는 보장되므로, 월드 입장 뒤에 이 경우가 생기면 서버 시야 처리의 오류다.
	enum class EObservedInconsistency
	{
		DuplicateSpawn,	// 이미 보이는 객체의 NotiSpawn
		UnknownDespawn,	// 보이지 않는 객체의 NotiDespawn
		UnknownMove		// 보이지 않는 객체의 NotiMoveStart·NotiMoveStop
	};

	class CObservedObjects final
	{
	public:
		const ObservedObjectUMap& GetObjects() const noexcept
		{
			return m_objects;
		}

		std::optional<GameCoreLib::SCoord2D> GetDestination(std::uint64_t id) const noexcept
		{
			const auto it = m_moving.find(id);
			return it == m_moving.end() ? std::nullopt : it->second.GetDestination();
		}

		// true + nullptr: 유효한 통지지만 현재 단계에서는 표시하지 않는다.
		bool Apply(const SNotiSpawn& packet, const CWorldMoveResponse& world, const SObservedObject*& outApplied) noexcept
		{
			outApplied = nullptr;
			const auto& object = packet.m_upObject;
			if (!object || !object->m_netEntityId ||
				(object->m_objectType != GameData::EObjectType::Character && object->m_objectType != GameData::EObjectType::Monster))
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
				SObservedObject observed{ object->m_objectType, static_cast<double>(object->m_xCm), static_cast<double>(object->m_yCm) };
				if (object->m_objectType == GameData::EObjectType::Character)
				{
					observed.m_nickname = static_cast<const SCharacterObjectData&>(*object).m_nickname;
				}
				else
				{
					observed.m_monsterId = static_cast<const SMonsterObjectData&>(*object).m_monsterId;
				}
				auto it = m_objects.insert_or_assign(object->m_netEntityId, std::move(observed)).first;
				if (object->m_isMoving && (object->m_xCm != object->m_destXCm || object->m_yCm != object->m_destYCm))
				{
					m_moving[object->m_netEntityId].SetDestination(
						{static_cast<double>(object->m_destXCm), static_cast<double>(object->m_destYCm)});
				}
				else
				{
					m_moving.erase(object->m_netEntityId);
				}
				outApplied = &it->second;
				return true;
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
		}

		bool Remove(std::uint64_t netEntityId, const CWorldMoveResponse& world) noexcept
		{
			if (!world.AcceptsNearby())
			{
				return false;
			}
			m_objects.erase(netEntityId);
			m_moving.erase(netEntityId);
			return true;
		}
		bool ClearIfRejected(const CWorldMoveResponse& world) noexcept
		{
			if (world.GetState() != CWorldMoveResponse::EState::Rejected)
			{
				return false;
			}
			Clear();
			return true;
		}
		bool Start(const SNotiMoveStart& packet, const CWorldMoveResponse& world) noexcept
		{
			auto it = m_objects.find(packet.m_netEntityId);
			if (!world.AcceptsNearby() || it == m_objects.end())
			{
				return true;
			}
			try
			{
				if (packet.m_startXCm == packet.m_destXCm && packet.m_startYCm == packet.m_destYCm)
				{
					m_moving.erase(it->first);
				}
				else
				{
					m_moving[it->first].SetDestination({static_cast<double>(packet.m_destXCm), static_cast<double>(packet.m_destYCm)});
				}
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
			it->second.m_xCm = packet.m_startXCm;
			it->second.m_yCm = packet.m_startYCm;
			return true;
		}
		void Stop(const SNotiMoveStop& packet, const CWorldMoveResponse& world) noexcept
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
		template<typename TOnMoved>
		void Step(double speedCmPerSecond, double deltaSeconds, TOnMoved&& onMoved) noexcept
		{
			if (speedCmPerSecond <= 0 || deltaSeconds <= 0)
			{
				return;
			}
			for (auto it = m_moving.begin(); it != m_moving.end(); )
			{
				auto& object = m_objects.at(it->first);
				auto& movement = it->second;
				const auto next = movement.Update({object.m_xCm, object.m_yCm}, speedCmPerSecond, deltaSeconds);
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
		ObservedObjectUMap m_objects;
		MovingObjectUMap m_moving;
	};
}
