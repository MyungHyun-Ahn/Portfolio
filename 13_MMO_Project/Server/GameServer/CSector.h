#pragma once

namespace GameServer
{
	class CSector
	{
	public:
		CSector() = default;
		CSector(const CSector &) = delete;
		CSector &operator=(const CSector &) = delete;
		CSector(CSector &&) = default;
		CSector &operator=(CSector &&) = default;

		[[nodiscard]]
		bool 					EnterObject(const CObjectPtr &spObject);
		[[nodiscard]]
		bool 					LeaveObject(NetEntityId netEntityId);

		[[nodiscard]]
		const SectorObjectUMap 	&GetObjects() const noexcept;
		[[nodiscard]]
		const PlayerIdUSet 		&GetPlayerIds() const noexcept;

	private:
		SectorObjectUMap 		m_objects;
		PlayerIdUSet 			m_playerIds;
	};
}
