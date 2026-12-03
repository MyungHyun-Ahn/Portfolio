// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketSend.g.h"

namespace Game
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

	ServerNetworkLib::SendPacketPtr MakePacketResLogin(
		::GameData::EResultCode result,
		const SCharacterData &characterData) noexcept
	{
		SResLogin packet;
		packet.m_result = result;
		packet.m_characterData = characterData;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResMoveStart(
		::GameData::EResultCode result) noexcept
	{
		SResMoveStart packet;
		packet.m_result = result;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStart(
		std::uint64_t netEntityId,
		std::int32_t startXCm,
		std::int32_t startYCm,
		std::int32_t destXCm,
		std::int32_t destYCm) noexcept
	{
		SNotiMoveStart packet;
		packet.m_netEntityId = netEntityId;
		packet.m_startXCm = startXCm;
		packet.m_startYCm = startYCm;
		packet.m_destXCm = destXCm;
		packet.m_destYCm = destYCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResMoveStop(
		::GameData::EResultCode result) noexcept
	{
		SResMoveStop packet;
		packet.m_result = result;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStop(
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		SNotiMoveStop packet;
		packet.m_netEntityId = netEntityId;
		packet.m_xCm = xCm;
		packet.m_yCm = yCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveSync(
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		SNotiMoveSync packet;
		packet.m_netEntityId = netEntityId;
		packet.m_xCm = xCm;
		packet.m_yCm = yCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawn(
		std::uint64_t netEntityId) noexcept
	{
		SNotiDespawn packet;
		packet.m_netEntityId = netEntityId;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawn(
		std::unique_ptr<SObjectData> upObject) noexcept
	{
		SNotiSpawn packet;
		packet.m_upObject = std::move(upObject);
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResWorldMove(
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId) noexcept
	{
		SResWorldMove packet;
		packet.m_result = result;
		packet.m_mapId = mapId;
		packet.m_instanceId = instanceId;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResWorldMoveCompletion(
		::GameData::EResultCode result,
		std::uint64_t netEntityId,
		std::int32_t spawnXCm,
		std::int32_t spawnYCm) noexcept
	{
		SResWorldMoveCompletion packet;
		packet.m_result = result;
		packet.m_netEntityId = netEntityId;
		packet.m_spawnXCm = spawnXCm;
		packet.m_spawnYCm = spawnYCm;
		return MakePacket(packet);
	}

	bool CServerPacketSender::SendResLogin(
		UINT64 sessionId,
		::GameData::EResultCode result,
		const SCharacterData &characterData) noexcept
	{
		return SendPacket(sessionId, MakePacketResLogin(result, characterData));
	}

	bool CServerPacketSender::SendResMoveStart(
		UINT64 sessionId,
		::GameData::EResultCode result) noexcept
	{
		return SendPacket(sessionId, MakePacketResMoveStart(result));
	}

	bool CServerPacketSender::SendNotiMoveStart(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::int32_t startXCm,
		std::int32_t startYCm,
		std::int32_t destXCm,
		std::int32_t destYCm) noexcept
	{
		return SendPacket(sessionId, MakePacketNotiMoveStart(netEntityId, startXCm, startYCm, destXCm, destYCm));
	}

	bool CServerPacketSender::SendResMoveStop(
		UINT64 sessionId,
		::GameData::EResultCode result) noexcept
	{
		return SendPacket(sessionId, MakePacketResMoveStop(result));
	}

	bool CServerPacketSender::SendNotiMoveStop(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		return SendPacket(sessionId, MakePacketNotiMoveStop(netEntityId, xCm, yCm));
	}

	bool CServerPacketSender::SendNotiMoveSync(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		return SendPacket(sessionId, MakePacketNotiMoveSync(netEntityId, xCm, yCm));
	}

	bool CServerPacketSender::SendNotiDespawn(
		UINT64 sessionId,
		std::uint64_t netEntityId) noexcept
	{
		return SendPacket(sessionId, MakePacketNotiDespawn(netEntityId));
	}

	bool CServerPacketSender::SendNotiSpawn(
		UINT64 sessionId,
		std::unique_ptr<SObjectData> upObject) noexcept
	{
		return SendPacket(sessionId, MakePacketNotiSpawn(std::move(upObject)));
	}

	bool CServerPacketSender::SendResWorldMove(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId) noexcept
	{
		return SendPacket(sessionId, MakePacketResWorldMove(result, mapId, instanceId));
	}

	bool CServerPacketSender::SendResWorldMoveCompletion(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint64_t netEntityId,
		std::int32_t spawnXCm,
		std::int32_t spawnYCm) noexcept
	{
		return SendPacket(sessionId, MakePacketResWorldMoveCompletion(result, netEntityId, spawnXCm, spawnYCm));
	}
}
