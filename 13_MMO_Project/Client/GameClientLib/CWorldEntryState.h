#pragma once

namespace GameClientLib
{
	class CWorldEntryState final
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
			m_mapId = mapId;
			m_state = EState::Waiting;
		}
		// 입장을 마친 상태(Completed)에서 다른 맵으로 옮기는 요청이다. 응답이 올 때까지 상태를 Completed에 둔다.
		// 서버에서는 아직 이전 맵에 있으므로 주변 통지를 계속 받아야 한다. 대기 중에는 두 번째 요청을 보내지 않는다.
		bool CanRequestMove() const noexcept
		{
			return m_state == EState::Completed && m_pendingMapId == 0;
		}
		void OnMoveSubmitted(std::uint32_t mapId) noexcept
		{
			m_pendingMapId = mapId;
		}
		// 서버가 이 맵 인스턴스로 옮겼다. 맵을 불러온 뒤 완료 요청을 보낼 차례다.
		void StartLoading(std::uint32_t mapId, std::uint64_t instanceId) noexcept
		{
			m_mapId = mapId;
			m_instanceId = instanceId;
			m_state = EState::Loading;
		}
		bool IsMovePending() const noexcept
		{
			return m_pendingMapId != 0;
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
			return m_instanceId ? m_mapId : 0;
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

		bool ApplyCompletion(const Game::SResWorldMoveCompletion& packet) noexcept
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

		bool Apply(const Game::SResWorldMove& packet) noexcept
		{
			if (IsMovePending())
			{
				// 맵 간 이동의 응답이다. 거절이면 대기만 풀고 이전 맵의 입장 상태를 그대로 둔다.
				const auto mapId = m_pendingMapId;
				if (packet.m_result == GameData::EResultCode::Rejected && !packet.m_mapId && !packet.m_instanceId)
				{
					m_pendingMapId = 0;
					return true;
				}
				if (packet.m_result != GameData::EResultCode::Success || packet.m_mapId != mapId || !packet.m_instanceId)
				{
					return false;
				}
				m_pendingMapId = 0;
				StartLoading(mapId, packet.m_instanceId);
				return true;
			}
			if (m_state != EState::Waiting)
			{
				return false;
			}
			if (packet.m_result == GameData::EResultCode::Rejected && !packet.m_mapId && !packet.m_instanceId)
			{
				m_state = EState::Rejected;
				return true;
			}
			if (packet.m_result != GameData::EResultCode::Success || packet.m_mapId != m_mapId || !packet.m_instanceId)
			{
				return false;
			}
			StartLoading(m_mapId, packet.m_instanceId);
			return true;
		}

	private:
		EState m_state = EState::Idle;
		std::uint32_t m_mapId = 0;
		// 응답을 기다리는 맵 간 이동의 대상 맵. 0이면 대기 중이 아니다.
		std::uint32_t m_pendingMapId = 0;
		std::uint64_t m_instanceId = 0;
		std::uint64_t m_netEntityId = 0;
		std::int32_t m_spawnXCm = 0;
		std::int32_t m_spawnYCm = 0;
	};
}
