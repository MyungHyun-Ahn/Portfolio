// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketSend.g.h"

namespace Chatting
{
	CServerPacketSender::CServerPacketSender(ServerNetworkLib::CServer &server) noexcept
		: m_server(server)
	{
	}

	bool CServerPacketSender::SendPacket(UINT64 sessionId, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept
	{
		auto *pPacket = spPacket.GetRealPtr();
		if (pPacket == nullptr)
		{
			return false;
		}
		return m_server.SendPacket(sessionId, pPacket);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResMessage(
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept
	{
		SResMessage packet;
		packet.m_accountNo = accountNo;
		packet.m_id = id;
		packet.m_nickname = nickname;
		packet.m_message = message;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketMessageNoti(
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept
	{
		SMessageNoti packet;
		packet.m_accountNo = accountNo;
		packet.m_id = id;
		packet.m_nickname = nickname;
		packet.m_message = message;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResLogin(
		std::uint8_t status,
		std::int64_t accountNo) noexcept
	{
		SResLogin packet;
		packet.m_status = status;
		packet.m_accountNo = accountNo;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResSectorMove(
		std::int64_t accountNo,
		std::uint16_t sectorX,
		std::uint16_t sectorY) noexcept
	{
		SResSectorMove packet;
		packet.m_accountNo = accountNo;
		packet.m_sectorX = sectorX;
		packet.m_sectorY = sectorY;
		return MakePacket(packet);
	}

	bool CServerPacketSender::SendResMessage(
		UINT64 sessionId,
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept
	{
		return SendPacket(sessionId, MakePacketResMessage(accountNo, id, nickname, message));
	}

	bool CServerPacketSender::SendNotiMessage(
		UINT64 sessionId,
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept
	{
		return SendPacket(sessionId, MakePacketMessageNoti(accountNo, id, nickname, message));
	}

	bool CServerPacketSender::SendResLogin(
		UINT64 sessionId,
		std::uint8_t status,
		std::int64_t accountNo) noexcept
	{
		return SendPacket(sessionId, MakePacketResLogin(status, accountNo));
	}

	bool CServerPacketSender::SendResSectorMove(
		UINT64 sessionId,
		std::int64_t accountNo,
		std::uint16_t sectorX,
		std::uint16_t sectorY) noexcept
	{
		return SendPacket(sessionId, MakePacketResSectorMove(accountNo, sectorX, sectorY));
	}
}
