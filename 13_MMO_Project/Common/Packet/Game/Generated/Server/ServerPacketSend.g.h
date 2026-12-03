// PacketGenerator generated file. Do not edit.
#pragma once

namespace GameData
{
	enum class EResultCode : std::uint32_t;
}

namespace Game
{
	struct SCharacterData;
	struct SObjectData;
	struct SResLogin;
	struct SResMoveStart;
	struct SNotiMoveStart;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SNotiDespawn;
	struct SNotiSpawn;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	template<typename TPacket>
		requires (
			std::same_as<TPacket, SResLogin> ||
			std::same_as<TPacket, SResMoveStart> ||
			std::same_as<TPacket, SNotiMoveStart> ||
			std::same_as<TPacket, SResMoveStop> ||
			std::same_as<TPacket, SNotiMoveStop> ||
			std::same_as<TPacket, SNotiMoveSync> ||
			std::same_as<TPacket, SNotiDespawn> ||
			std::same_as<TPacket, SNotiSpawn> ||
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
	ServerNetworkLib::SendPacketPtr MakePacketResMoveStart(
		::GameData::EResultCode result) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStart(
		std::uint64_t netEntityId,
		std::int32_t startXCm,
		std::int32_t startYCm,
		std::int32_t destXCm,
		std::int32_t destYCm) noexcept;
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
	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawn(
		std::uint64_t netEntityId) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawn(
		std::unique_ptr<SObjectData> upObject) noexcept;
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
		bool SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;

		bool SendResLogin(
			UINT64 sessionId,
			::GameData::EResultCode result,
			const SCharacterData &characterData) noexcept;
		bool SendResMoveStart(
			UINT64 sessionId,
			::GameData::EResultCode result) noexcept;
		bool SendNotiMoveStart(
			UINT64 sessionId,
			std::uint64_t netEntityId,
			std::int32_t startXCm,
			std::int32_t startYCm,
			std::int32_t destXCm,
			std::int32_t destYCm) noexcept;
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
		bool SendNotiDespawn(
			UINT64 sessionId,
			std::uint64_t netEntityId) noexcept;
		bool SendNotiSpawn(
			UINT64 sessionId,
			std::unique_ptr<SObjectData> upObject) noexcept;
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
		ServerNetworkLib::CServer &m_server;
	};
}
