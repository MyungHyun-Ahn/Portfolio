// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "NetworkCommonLibPch.h"
#include "MHLib/serialization/ISerializable.h"
#include <functional>
#include <utility>
#include <vector>
#include "IncludePacketAll.g.h"
#include "ClientPacketDispatch.g.h"
#include "IClientPacketHandler.g.h"

namespace Game
{
	namespace
	{
		using PacketFunction = std::function<bool(NetworkCommonLib::CSerializableBuffer &, IClientPacketHandler &)>;

		// 본문 검증에 성공하면 등록된 수신 핸들러를 호출한다.
		template<typename TPacket, bool (IClientPacketHandler::*Handler)(const TPacket &) noexcept>
		bool HandlePacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept
		{
			TPacket packet;
			message >> packet;
			return message.IsValid() && message.GetDataSize() == 0 && (handler.*Handler)(packet);
		}

		// 수신 방향의 패킷 핸들러를 opcode별로 한 번 등록한다.
		std::vector<PacketFunction> MakePacketFunctionTable()
		{
			std::vector<PacketFunction> funcTable(28);
			funcTable[static_cast<std::uint16_t>(EPacketType::ResLogin)] =
				HandlePacket<SResLogin, &IClientPacketHandler::HandleResLogin>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiMyCharacterStatus)] =
				HandlePacket<SNotiMyCharacterStatus, &IClientPacketHandler::HandleNotiMyCharacterStatus>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResSkill)] =
				HandlePacket<SResSkill, &IClientPacketHandler::HandleResSkill>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiSkill)] =
				HandlePacket<SNotiSkill, &IClientPacketHandler::HandleNotiSkill>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiSkillCast)] =
				HandlePacket<SNotiSkillCast, &IClientPacketHandler::HandleNotiSkillCast>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiSkillHit)] =
				HandlePacket<SNotiSkillHit, &IClientPacketHandler::HandleNotiSkillHit>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiDespawn)] =
				HandlePacket<SNotiDespawn, &IClientPacketHandler::HandleNotiDespawn>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiDespawnList)] =
				HandlePacket<SNotiDespawnList, &IClientPacketHandler::HandleNotiDespawnList>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiHpChange)] =
				HandlePacket<SNotiHpChange, &IClientPacketHandler::HandleNotiHpChange>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResMoveStart)] =
				HandlePacket<SResMoveStart, &IClientPacketHandler::HandleResMoveStart>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiMoveStartList)] =
				HandlePacket<SNotiMoveStartList, &IClientPacketHandler::HandleNotiMoveStartList>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResMoveStop)] =
				HandlePacket<SResMoveStop, &IClientPacketHandler::HandleResMoveStop>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiMoveStop)] =
				HandlePacket<SNotiMoveStop, &IClientPacketHandler::HandleNotiMoveStop>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiMoveSync)] =
				HandlePacket<SNotiMoveSync, &IClientPacketHandler::HandleNotiMoveSync>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResRevive)] =
				HandlePacket<SResRevive, &IClientPacketHandler::HandleResRevive>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiSpawn)] =
				HandlePacket<SNotiSpawn, &IClientPacketHandler::HandleNotiSpawn>;
			funcTable[static_cast<std::uint16_t>(EPacketType::NotiSpawnList)] =
				HandlePacket<SNotiSpawnList, &IClientPacketHandler::HandleNotiSpawnList>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResWorldMove)] =
				HandlePacket<SResWorldMove, &IClientPacketHandler::HandleResWorldMove>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ResWorldMoveCompletion)] =
				HandlePacket<SResWorldMoveCompletion, &IClientPacketHandler::HandleResWorldMoveCompletion>;
			return funcTable;
		}

		const auto kFuncTable = MakePacketFunctionTable();
	}

	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept
	{
		std::uint16_t opcode = 0;
		message >> opcode;
		if (!message.IsValid())
		{
			return false;
		}
		if (opcode >= kFuncTable.size() || !kFuncTable[opcode])
		{
			return false;
		}
		return kFuncTable[opcode](message, handler);
	}
}
