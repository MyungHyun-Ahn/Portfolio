#pragma once

#include <unordered_map>

namespace Game
{
	struct SObservedObject
	{
		GameData::EObjectType m_objectType;
		std::int32_t m_xCm;
		std::int32_t m_yCm;
		std::wstring m_nickname;
	};

	class CObservedObjects final
	{
	public:
		using Objects = std::unordered_map<std::uint64_t, SObservedObject>;
		const Objects& GetObjects() const noexcept { return m_objects; }

		// true + nullptr: 유효한 통지지만 현재 단계에서는 표시하지 않는다.
		bool Apply(const SNotiSpawn& packet, const CWorldMoveResponse& world, const SObservedObject*& applied) noexcept
		{
			applied = nullptr;
			const auto& object = packet.m_upObject;
			if (!object || !object->m_netEntityId || object->m_objectType != GameData::EObjectType::Character) return false;
			if (!world.AcceptsNearby()) return true;
			// ReadFrom이 종류에 맞게 만든 객체에서 값만 복사한다. 패킷은 디스패치가 끝나면 소멸한다.
			const auto& character = static_cast<const SCharacterObjectData&>(*packet.m_upObject);
			try
			{
				auto it = m_objects.insert_or_assign(character.m_netEntityId, SObservedObject{
					character.m_objectType, character.m_xCm, character.m_yCm, character.m_nickname }).first;
				applied = &it->second;
				return true;
			}
			catch (const std::bad_alloc&)
			{
				return false;
			}
		}

		bool Remove(std::uint64_t netEntityId, const CWorldMoveResponse& world) noexcept
		{
			if (!world.AcceptsNearby()) return false;
			m_objects.erase(netEntityId);
			return true;
		}
		bool ClearIfRejected(const CWorldMoveResponse& world) noexcept
		{
			if (world.GetState() != CWorldMoveResponse::EState::Rejected) return false;
			Clear();
			return true;
		}
		void Clear() noexcept { m_objects.clear(); }

	private:
		Objects m_objects;
	};
}
