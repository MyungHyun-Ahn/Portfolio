#pragma once

namespace Game
{
	class CWorldMoveResponse final
	{
	public:
		enum class EState
		{
			Idle,
			Waiting,
			Loading,
			AwaitingCompletion,
			Completed,
			Rejected
		};

		void OnSubmitted(std::uint32_t mapId) noexcept
		{
			m_requestedMapId = mapId;
			m_state = EState::Waiting;
		}
		bool AcceptsNearby() const noexcept
		{
			return m_state == EState::AwaitingCompletion || m_state == EState::Completed;
		}
		EState GetState() const noexcept
		{
			return m_state;
		}
		std::uint32_t GetMapId() const noexcept
		{
			return m_instanceId ? m_requestedMapId : 0;
		}
		std::uint64_t GetInstanceId() const noexcept
		{
			return m_instanceId;
		}

		bool GetSelfSpawn(std::uint64_t& outId, int& outX, int& outY) const noexcept
		{
			if (m_state != EState::Completed)
			{
				return false;
			}
			outId = m_netEntityId;
			outX = m_spawnXCm;
			outY = m_spawnYCm;
			return true;
		}

		void OnCompletionSubmitted() noexcept
		{
			m_state = EState::AwaitingCompletion;
		}

		bool ApplyCompletion(const SResWorldMoveCompletion& packet) noexcept
		{
			if (m_state == EState::Completed)
			{
				return packet.m_result == GameData::EResultCode::Success && packet.m_netEntityId == m_netEntityId &&
					packet.m_spawnXCm == m_spawnXCm && packet.m_spawnYCm == m_spawnYCm;
			}
			if (m_state != EState::AwaitingCompletion)
			{
				return false;
			}
			if (packet.m_result == GameData::EResultCode::Rejected && !packet.m_netEntityId && !packet.m_spawnXCm && !packet.m_spawnYCm)
			{
				m_state = EState::Rejected;
				return true;
			}
			if (packet.m_result != GameData::EResultCode::Success || !packet.m_netEntityId)
			{
				return false;
			}
			m_netEntityId = packet.m_netEntityId;
			m_spawnXCm = packet.m_spawnXCm;
			m_spawnYCm = packet.m_spawnYCm;
			m_state = EState::Completed;
			return true;
		}

		bool Apply(const SResWorldMove& packet) noexcept
		{
			if (m_state != EState::Waiting)
			{
				return false;
			}
			if (packet.m_result == GameData::EResultCode::Rejected && !packet.m_mapId && !packet.m_instanceId)
			{
				m_state = EState::Rejected;
				return true;
			}
			if (packet.m_result != GameData::EResultCode::Success || packet.m_mapId != m_requestedMapId || !packet.m_instanceId)
			{
				return false;
			}
			m_instanceId = packet.m_instanceId;
			m_state = EState::Loading;
			return true;
		}

	private:
		EState m_state = EState::Idle;
		std::uint32_t m_requestedMapId = 0;
		std::uint64_t m_instanceId = 0;
		std::uint64_t m_netEntityId = 0;
		std::int32_t m_spawnXCm = 0;
		std::int32_t m_spawnYCm = 0;
	};
}
