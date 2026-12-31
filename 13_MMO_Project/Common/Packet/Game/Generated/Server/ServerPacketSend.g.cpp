// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "ServerNetworkLibPch.h"
#include "CSerializableBuffer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketDispatch.g.h"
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

	ServerNetworkLib::SendPacketPtr MakePacketResLogin(
		::GameData::EResultCode result,
		const SCharacterData &characterData) noexcept
	{
		SResLogin packet;
		packet.m_result = result;
		packet.m_characterData = characterData;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiMyCharacterStatus(
		std::uint32_t hp,
		std::uint32_t maxHp) noexcept
	{
		SNotiMyCharacterStatus packet;
		packet.m_hp = hp;
		packet.m_maxHp = maxHp;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResSkill(
		::GameData::EResultCode result,
		std::uint32_t requestId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm) noexcept
	{
		SResSkill packet;
		packet.m_result = result;
		packet.m_requestId = requestId;
		packet.m_skillId = skillId;
		packet.m_originXCm = originXCm;
		packet.m_originYCm = originYCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSkill(
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept
	{
		SNotiSkill packet;
		packet.m_casterId = casterId;
		packet.m_skillId = skillId;
		packet.m_originXCm = originXCm;
		packet.m_originYCm = originYCm;
		packet.m_aimXCm = aimXCm;
		packet.m_aimYCm = aimYCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSkillCast(
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept
	{
		SNotiSkillCast packet;
		packet.m_casterId = casterId;
		packet.m_skillId = skillId;
		packet.m_originXCm = originXCm;
		packet.m_originYCm = originYCm;
		packet.m_aimXCm = aimXCm;
		packet.m_aimYCm = aimYCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSkillHit(
		std::uint64_t casterId,
		std::uint32_t requestId,
		std::uint32_t skillId,
		const std::vector<SSkillHit> &hits) noexcept
	{
		SNotiSkillHit packet;
		packet.m_casterId = casterId;
		packet.m_requestId = requestId;
		packet.m_skillId = skillId;
		packet.m_hits = hits;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawn(
		std::uint64_t netEntityId) noexcept
	{
		SNotiDespawn packet;
		packet.m_netEntityId = netEntityId;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiDespawnList(
		const std::vector<std::uint64_t> &netEntityIds) noexcept
	{
		SNotiDespawnList packet;
		packet.m_netEntityIds = netEntityIds;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiHpChange(
		std::uint64_t netEntityId,
		std::uint32_t hp) noexcept
	{
		SNotiHpChange packet;
		packet.m_netEntityId = netEntityId;
		packet.m_hp = hp;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketResMoveStart(
		::GameData::EResultCode result) noexcept
	{
		SResMoveStart packet;
		packet.m_result = result;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiMoveStartList(
		const std::vector<SMoveStartData> &moves) noexcept
	{
		SNotiMoveStartList packet;
		packet.m_moves = moves;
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

	ServerNetworkLib::SendPacketPtr MakePacketResRevive(
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		SResRevive packet;
		packet.m_result = result;
		packet.m_mapId = mapId;
		packet.m_instanceId = instanceId;
		packet.m_xCm = xCm;
		packet.m_yCm = yCm;
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawn(
		std::unique_ptr<SObjectData> upObject) noexcept
	{
		SNotiSpawn packet;
		packet.m_upObject = std::move(upObject);
		return MakePacket(packet);
	}

	ServerNetworkLib::SendPacketPtr MakePacketNotiSpawnList(
		std::vector<std::unique_ptr<SObjectData>> objects) noexcept
	{
		SNotiSpawnList packet;
		packet.m_objects = std::move(objects);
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
		const auto spPacket = MakePacketResLogin(result, characterData);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResLogin));
	}

	bool CServerPacketSender::SendNotiMyCharacterStatus(
		UINT64 sessionId,
		std::uint32_t hp,
		std::uint32_t maxHp) noexcept
	{
		const auto spPacket = MakePacketNotiMyCharacterStatus(hp, maxHp);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiMyCharacterStatus));
	}

	bool CServerPacketSender::SendResSkill(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint32_t requestId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm) noexcept
	{
		const auto spPacket = MakePacketResSkill(result, requestId, skillId, originXCm, originYCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResSkill));
	}

	bool CServerPacketSender::SendNotiSkill(
		UINT64 sessionId,
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept
	{
		const auto spPacket = MakePacketNotiSkill(casterId, skillId, originXCm, originYCm, aimXCm, aimYCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiSkill));
	}

	bool CServerPacketSender::SendNotiSkillCast(
		UINT64 sessionId,
		std::uint64_t casterId,
		std::uint32_t skillId,
		std::int32_t originXCm,
		std::int32_t originYCm,
		std::int32_t aimXCm,
		std::int32_t aimYCm) noexcept
	{
		const auto spPacket = MakePacketNotiSkillCast(casterId, skillId, originXCm, originYCm, aimXCm, aimYCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiSkillCast));
	}

	bool CServerPacketSender::SendNotiSkillHit(
		UINT64 sessionId,
		std::uint64_t casterId,
		std::uint32_t requestId,
		std::uint32_t skillId,
		const std::vector<SSkillHit> &hits) noexcept
	{
		const auto spPacket = MakePacketNotiSkillHit(casterId, requestId, skillId, hits);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiSkillHit));
	}

	bool CServerPacketSender::SendNotiDespawn(
		UINT64 sessionId,
		std::uint64_t netEntityId) noexcept
	{
		const auto spPacket = MakePacketNotiDespawn(netEntityId);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiDespawn));
	}

	bool CServerPacketSender::SendNotiDespawnList(
		UINT64 sessionId,
		const std::vector<std::uint64_t> &netEntityIds) noexcept
	{
		const auto spPacket = MakePacketNotiDespawnList(netEntityIds);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiDespawnList));
	}

	bool CServerPacketSender::SendNotiHpChange(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::uint32_t hp) noexcept
	{
		const auto spPacket = MakePacketNotiHpChange(netEntityId, hp);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiHpChange));
	}

	bool CServerPacketSender::SendResMoveStart(
		UINT64 sessionId,
		::GameData::EResultCode result) noexcept
	{
		const auto spPacket = MakePacketResMoveStart(result);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResMoveStart));
	}

	bool CServerPacketSender::SendNotiMoveStartList(
		UINT64 sessionId,
		const std::vector<SMoveStartData> &moves) noexcept
	{
		const auto spPacket = MakePacketNotiMoveStartList(moves);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiMoveStartList));
	}

	bool CServerPacketSender::SendResMoveStop(
		UINT64 sessionId,
		::GameData::EResultCode result) noexcept
	{
		const auto spPacket = MakePacketResMoveStop(result);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResMoveStop));
	}

	bool CServerPacketSender::SendNotiMoveStop(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		const auto spPacket = MakePacketNotiMoveStop(netEntityId, xCm, yCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiMoveStop));
	}

	bool CServerPacketSender::SendNotiMoveSync(
		UINT64 sessionId,
		std::uint64_t netEntityId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		const auto spPacket = MakePacketNotiMoveSync(netEntityId, xCm, yCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiMoveSync));
	}

	bool CServerPacketSender::SendResRevive(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId,
		std::int32_t xCm,
		std::int32_t yCm) noexcept
	{
		const auto spPacket = MakePacketResRevive(result, mapId, instanceId, xCm, yCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResRevive));
	}

	bool CServerPacketSender::SendNotiSpawn(
		UINT64 sessionId,
		std::unique_ptr<SObjectData> upObject) noexcept
	{
		const auto spPacket = MakePacketNotiSpawn(std::move(upObject));
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiSpawn));
	}

	bool CServerPacketSender::SendNotiSpawnList(
		UINT64 sessionId,
		std::vector<std::unique_ptr<SObjectData>> objects) noexcept
	{
		const auto spPacket = MakePacketNotiSpawnList(std::move(objects));
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::NotiSpawnList));
	}

	bool CServerPacketSender::SendResWorldMove(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint32_t mapId,
		std::uint64_t instanceId) noexcept
	{
		const auto spPacket = MakePacketResWorldMove(result, mapId, instanceId);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResWorldMove));
	}

	bool CServerPacketSender::SendResWorldMoveCompletion(
		UINT64 sessionId,
		::GameData::EResultCode result,
		std::uint64_t netEntityId,
		std::int32_t spawnXCm,
		std::int32_t spawnYCm) noexcept
	{
		const auto spPacket = MakePacketResWorldMoveCompletion(result, netEntityId, spawnXCm, spawnYCm);
		return sendPacket(sessionId, spPacket.GetRealPtr(), static_cast<std::uint16_t>(EPacketType::ResWorldMoveCompletion));
	}
}
