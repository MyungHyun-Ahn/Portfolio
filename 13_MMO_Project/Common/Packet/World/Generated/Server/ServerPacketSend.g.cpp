// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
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
		return m_server.SendPacket(sessionId, pPacket);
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
		return SendPacket(sessionId, MakePacketResAdd(mapId, total, result));
	}

	bool CServerPacketSender::SendResChange(
		UINT64 sessionId,
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		return SendPacket(sessionId, MakePacketResChange(mapId, characterValue, result));
	}

	bool CServerPacketSender::SendResMove(
		UINT64 sessionId,
		std::uint64_t mapId,
		std::uint64_t characterValue,
		std::uint16_t result) noexcept
	{
		return SendPacket(sessionId, MakePacketResMove(mapId, characterValue, result));
	}
}
