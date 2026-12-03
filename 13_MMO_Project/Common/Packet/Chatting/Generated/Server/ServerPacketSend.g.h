// PacketGenerator generated file. Do not edit.
#pragma once

namespace Chatting
{
	struct SResMessage;
	struct SMessageNoti;
	struct SResLogin;
	struct SResSectorMove;

	template<typename TPacket>
		requires (
			std::same_as<TPacket, SResMessage> ||
			std::same_as<TPacket, SMessageNoti> ||
			std::same_as<TPacket, SResLogin> ||
			std::same_as<TPacket, SResSectorMove>)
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
	ServerNetworkLib::SendPacketPtr MakePacketResMessage(
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketMessageNoti(
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResLogin(
		std::uint8_t status,
		std::int64_t accountNo) noexcept;
	[[nodiscard]]
	ServerNetworkLib::SendPacketPtr MakePacketResSectorMove(
		std::int64_t accountNo,
		std::uint16_t sectorX,
		std::uint16_t sectorY) noexcept;

	class CServerPacketSender
	{
	public:
		explicit CServerPacketSender(ServerNetworkLib::CServer &server) noexcept;

		// 버퍼 준비가 실패하면 false, 그 외에는 네트워크 서버의 큐 접수 결과를 반환한다.
		bool SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept;

		bool SendResMessage(
			UINT64 sessionId,
			std::int64_t accountNo,
			const std::wstring &id,
			const std::wstring &nickname,
			const std::wstring &message) noexcept;
		bool SendNotiMessage(
			UINT64 sessionId,
			std::int64_t accountNo,
			const std::wstring &id,
			const std::wstring &nickname,
			const std::wstring &message) noexcept;
		bool SendResLogin(
			UINT64 sessionId,
			std::uint8_t status,
			std::int64_t accountNo) noexcept;
		bool SendResSectorMove(
			UINT64 sessionId,
			std::int64_t accountNo,
			std::uint16_t sectorX,
			std::uint16_t sectorY) noexcept;

	private:
		ServerNetworkLib::CServer &m_server;
	};
}
