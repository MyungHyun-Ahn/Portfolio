// PacketGenerator generated file. Do not edit.
#pragma once

namespace GameData
{
	enum class EResultCode : std::uint32_t;
}

namespace Game
{
	struct SCharacterData;
	struct SSkillHit;
	struct SMoveStartData;
	struct SObjectData;
	struct SResLogin;
	struct SNotiMyCharacterStatus;
	struct SResSkill;
	struct SNotiSkill;
	struct SNotiSkillCast;
	struct SNotiSkillHit;
	struct SNotiDespawn;
	struct SNotiDespawnList;
	struct SNotiHpChange;
	struct SResMoveStart;
	struct SNotiMoveStartList;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SResRevive;
	struct SNotiSpawn;
	struct SNotiSpawnList;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	template<typename TPacket>
		requires (
			std::same_as<TPacket, SResLogin> ||
			std::same_as<TPacket, SNotiMyCharacterStatus> ||
			std::same_as<TPacket, SResSkill> ||
			std::same_as<TPacket, SNotiSkill> ||
			std::same_as<TPacket, SNotiSkillCast> ||
			std::same_as<TPacket, SNotiSkillHit> ||
			std::same_as<TPacket, SNotiDespawn> ||
			std::same_as<TPacket, SNotiDespawnList> ||
			std::same_as<TPacket, SNotiHpChange> ||
			std::same_as<TPacket, SResMoveStart> ||
			std::same_as<TPacket, SNotiMoveStartList> ||
			std::same_as<TPacket, SResMoveStop> ||
			std::same_as<TPacket, SNotiMoveStop> ||
			std::same_as<TPacket, SNotiMoveSync> ||
			std::same_as<TPacket, SResRevive> ||
			std::same_as<TPacket, SNotiSpawn> ||
			std::same_as<TPacket, SNotiSpawnList> ||
			std::same_as<TPacket, SResWorldMove> ||
			std::same_as<TPacket, SResWorldMoveCompletion>)
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacket(const TPacket &packet) noexcept
	{
		auto spBuffer = ServerNetworkLib::SendPacketPtr::MakeShared();
		*spBuffer << static_cast<std::uint16_t>(TPacket::kPacketType) << packet;
		if (!spBuffer->IsValid())
		{
			return {};
		}
		return spBuffer;
	}

	// 필드로 패킷을 채워 송신 버퍼를 만든다. 같은 버퍼를 여러 수신자에게 보낼 때 쓴다. 직렬화에 실패하면 빈 포인터를 반환한다.
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResLogin(
		::GameData::EResultCode result,
		const SCharacterData &characterData) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiMyCharacterStatus(
		std::uint32_t hp,
		std::uint32_t maxHp) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResSkill(
		::GameData::EResultCode result,
		std::uint32_t requestId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSkill(
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSkillCast(
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSkillHit(
		std::uint64_t casterId,
		std::uint32_t requestId,
		std::uint32_t skillId,
		const std::vector<SSkillHit> &hits) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawn(
		std::uint64_t netEntityId) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawnList(
		const std::vector<std::uint64_t> &netEntityIds) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiHpChange(
		std::uint64_t netEntityId,
		std::uint32_t hp) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResMoveStart(
		::GameData::EResultCode result) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStartList(
		const std::vector<SMoveStartData> &moves) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResMoveStop(
		::GameData::EResultCode result) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStop(
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveSync(
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResRevive(
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawn(
		std::unique_ptr<SObjectData> upObject) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawnList(
		std::vector<std::unique_ptr<SObjectData>> objects) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResWorldMove(
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResWorldMoveCompletion(
		::GameData::EResultCode result,
		std::uint64_t netEntityId,
		std::int32_t spawnXCm,
		std::int32_t spawnYCm) noexcept;

	class CServerPacketSender
	{
	public:
		explicit CServerPacketSender(ServerNetworkLib::CServer &server) noexcept;

		// 버퍼 준비가 실패하면 false, 그 외에는 네트워크 서버의 큐 접수 결과를 반환한다.
		// g_pPacketCounters가 있으면 버퍼 본문의 opcode를 읽어 센다. 첫 송신 뒤에는 본문이 인코딩될 수 있으므로(Net 모드)
		// 아직 아무에게도 보내지 않은 버퍼만 넘긴다. 같은 버퍼를 여러 세션에 보낼 때는 세션 목록을 받는 SendPacket을 쓴다.
		bool SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;

		// 같은 버퍼를 여러 세션에 보낸다. 보내기 전에 opcode를 한 번 읽어 두고 큐에 접수된 세션마다 센다.
		// 접수된 세션 수를 반환한다.
		size_t SendPacket(const std::vector<UINT64> &sessionIds, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;

		bool SendResLogin(
			UINT64 sessionId,
			::GameData::EResultCode result,
			const SCharacterData &characterData) noexcept;
		bool SendNotiMyCharacterStatus(
			UINT64 sessionId,
			std::uint32_t hp,
			std::uint32_t maxHp) noexcept;
		bool SendResSkill(
			UINT64 sessionId,
			::GameData::EResultCode result,
			std::uint32_t requestId,
			std::uint32_t skillId,
			std::int32_t originXCm,
			std::int32_t originYCm) noexcept;
		bool SendNotiSkill(
			UINT64 sessionId,
			std::uint64_t casterId,
			std::uint32_t skillId,
			std::int32_t originXCm,
			std::int32_t originYCm,
			std::int32_t aimXCm,
			std::int32_t aimYCm) noexcept;
		bool SendNotiSkillCast(
			UINT64 sessionId,
			std::uint64_t casterId,
			std::uint32_t skillId,
			std::int32_t originXCm,
			std::int32_t originYCm,
			std::int32_t aimXCm,
			std::int32_t aimYCm) noexcept;
		bool SendNotiSkillHit(
			UINT64 sessionId,
			std::uint64_t casterId,
			std::uint32_t requestId,
			std::uint32_t skillId,
			const std::vector<SSkillHit> &hits) noexcept;
		bool SendNotiDespawn(
			UINT64 sessionId,
			std::uint64_t netEntityId) noexcept;
		bool SendNotiDespawnList(
			UINT64 sessionId,
			const std::vector<std::uint64_t> &netEntityIds) noexcept;
		bool SendNotiHpChange(
			UINT64 sessionId,
			std::uint64_t netEntityId,
			std::uint32_t hp) noexcept;
		bool SendResMoveStart(
			UINT64 sessionId,
			::GameData::EResultCode result) noexcept;
		bool SendNotiMoveStartList(
			UINT64 sessionId,
			const std::vector<SMoveStartData> &moves) noexcept;
		bool SendResMoveStop(
			UINT64 sessionId,
			::GameData::EResultCode result) noexcept;
		bool SendNotiMoveStop(
			UINT64 sessionId,
			std::uint64_t netEntityId,
			std::int32_t xCm,
			std::int32_t yCm) noexcept;
		bool SendNotiMoveSync(
			UINT64 sessionId,
			std::uint64_t netEntityId,
			std::int32_t xCm,
			std::int32_t yCm) noexcept;
		bool SendResRevive(
			UINT64 sessionId,
			::GameData::EResultCode result,
			std::uint32_t mapId,
			std::uint64_t instanceId,
			std::int32_t xCm,
			std::int32_t yCm) noexcept;
		bool SendNotiSpawn(
			UINT64 sessionId,
			std::unique_ptr<SObjectData> upObject) noexcept;
		bool SendNotiSpawnList(
			UINT64 sessionId,
			std::vector<std::unique_ptr<SObjectData>> objects) noexcept;
		bool SendResWorldMove(
			UINT64 sessionId,
			::GameData::EResultCode result,
			std::uint32_t mapId,
			std::uint64_t instanceId) noexcept;
		bool SendResWorldMoveCompletion(
			UINT64 sessionId,
			::GameData::EResultCode result,
			std::uint64_t netEntityId,
			std::int32_t spawnXCm,
			std::int32_t spawnYCm) noexcept;

	private:
		// 큐에 접수되면 opcode로 송신 수를 센다. pPacket이 nullptr이면 false다.
		bool sendPacket(UINT64 sessionId, NetworkCommonLib::CSerializableBuffer *pPacket, std::uint16_t opcode) noexcept;

		// 버퍼 본문 첫 2바이트(opcode). 읽을 수 없으면 0이다.
		[[nodiscard]]
		static std::uint16_t peekOpcode(const NetworkCommonLib::CSerializableBuffer &packet) noexcept;

	private:
		ServerNetworkLib::CServer &m_server;
	};
}
