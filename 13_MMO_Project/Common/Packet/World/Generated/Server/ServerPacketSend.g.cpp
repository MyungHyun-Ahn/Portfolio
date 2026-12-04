// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketDispatch.g.h"
#include "ServerPacketSend.g.h"

namespace WorldServer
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

	ServerNetworkLib::SendPacketPtr MakePacketResAdd(
		std::uint64_t mapId,
		std::uint64_t total,
		std::uint16_t result) noexcept
	{
		SResAdd packet;
		packet.m_mapId = mapId;
		packet.m_total = total;
		packet.m_result = result;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResChange(
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		SResChange packet;
		packet.m_mapId = mapId;
		packet.m_characterValue = characterValue;
		packet.m_result = result;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResMove(
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		SResMove packet;
		packet.m_mapId = mapId;
		packet.m_characterValue = characterValue;
		packet.m_result = result;
		return MakePacket(packet);
	}

	bool CServerPacketSender::SendResAdd(
		UINT64 sessionId,
		std::uint64_t mapId,
		std::uint64_t total,
		std::uint16_t result) noexcept
	{
		const auto spPacket = MakePacketResAdd(mapId, total, result);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResAdd));
	}

	bool CServerPacketSender::SendResChange(
		UINT64 sessionId,
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		const auto spPacket = MakePacketResChange(mapId, characterValue, result);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResChange));
	}

	bool CServerPacketSender::SendResMove(
		UINT64 sessionId,
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		const auto spPacket = MakePacketResMove(mapId, characterValue, result);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResMove));
	}
}
