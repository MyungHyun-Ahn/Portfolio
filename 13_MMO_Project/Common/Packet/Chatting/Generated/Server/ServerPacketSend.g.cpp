// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketDispatch.g.h"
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
		const std::uint16_t opcode = g_pPacketCounters != nullptr ? peekOpcode(*pPacket) : 0;
		return sendPacket(sessionId, pPacket, opcode);
	}

	size_t CServerPacketSender::SendPacket(const std::vector<UINT64> &sessionIds, const ServerNetworkLib::SendPacketPtr &spPacket) noexcept
	{
		auto *pPacket = spPacket.GetRealPtr();
		if (pPacket == nullptr)
		{
			return 0;
		}
		// 아무에게도 보내기 전에 읽는다.
		const std::uint16_t opcode = g_pPacketCounters != nullptr ? peekOpcode(*pPacket) : 0;
		size_t acceptedCount = 0;
		for (const UINT64 sessionId : sessionIds)
		{
			if (sendPacket(sessionId, pPacket, opcode))
			{
				++acceptedCount;
			}
		}
		return acceptedCount;
	}

	bool CServerPacketSender::sendPacket(UINT64 sessionId, NetworkCommonLib::CSerializableBuffer *pPacket, std::uint16_t opcode) noexcept
	{
		if (pPacket == nullptr || !m_server.SendPacket(sessionId, pPacket))
		{
			return false;
		}
		SPacketCounters *pCounters = g_pPacketCounters;
		if (pCounters != nullptr && opcode <= kMaxPacketType)
		{
			pCounters->m_sent[opcode].fetch_add(1, std::memory_order_relaxed);
		}
		return true;
	}

	std::uint16_t CServerPacketSender::peekOpcode(const NetworkCommonLib::CSerializableBuffer &packet) noexcept
	{
		std::uint16_t opcode = 0;
		if (packet.GetDataSize() >= static_cast<int>(sizeof(opcode)))
		{
			std::memcpy(&opcode, packet.GetContentBufferPtr(), sizeof(opcode));
		}
		return opcode;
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
		const auto spPacket = MakePacketResMessage(accountNo, id, nickname, message);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResMessage));
	}

	bool CServerPacketSender::SendNotiMessage(
		UINT64 sessionId,
		std::int64_t accountNo,
		const std::wstring &id,
		const std::wstring &nickname,
		const std::wstring &message) noexcept
	{
		const auto spPacket = MakePacketMessageNoti(accountNo, id, nickname, message);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::MessageNoti));
	}

	bool CServerPacketSender::SendResLogin(
		UINT64 sessionId,
		std::uint8_t status,
		std::int64_t accountNo) noexcept
	{
		const auto spPacket = MakePacketResLogin(status, accountNo);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResLogin));
	}

	bool CServerPacketSender::SendResSectorMove(
		UINT64 sessionId,
		std::int64_t accountNo,
		std::uint16_t sectorX,
		std::uint16_t sectorY) noexcept
	{
		const auto spPacket = MakePacketResSectorMove(accountNo, sectorX, sectorY);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResSectorMove));
	}
}
