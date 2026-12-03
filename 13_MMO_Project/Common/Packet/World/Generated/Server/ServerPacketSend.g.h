// PacketGenerator generated file. Do not edit.
#pragma once

namespace WorldServer
{
	struct SResAdd;
	struct SResChange;
	struct SResMove;

	template<typename TPacket>
		requires (
			std::same_as<TPacket, SResAdd> ||
			std::same_as<TPacket, SResChange> ||
			std::same_as<TPacket, SResMove>)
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
	ServerNetworkLib::SendPacketPtr MakePacketResAdd(
		std::uint64_t mapId,
		std::uint64_t total,
		std::uint16_t result) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResChange(
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResMove(
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept;

	class CServerPacketSender
	{
	public:
		explicit CServerPacketSender(ServerNetworkLib::CServer &server) noexcept;

		// 버퍼 준비가 실패하면 false, 그 외에는 네트워크 서버의 큐 접수 결과를 반환한다.
		bool SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;

		bool SendResAdd(
			UINT64 sessionId,
			std::uint64_t mapId,
			std::uint64_t total,
			std::uint16_t result) noexcept;
		bool SendResChange(
			UINT64 sessionId,
			std::uint64_t mapId,
			std::uint64_t characterValue,
			std::uint16_t result) noexcept;
		bool SendResMove(
			UINT64 sessionId,
			std::uint64_t mapId,
			std::uint64_t characterValue,
			std::uint16_t result) noexcept;

	private:
		ServerNetworkLib::CServer &m_server;
	};
}
