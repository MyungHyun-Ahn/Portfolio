// PacketGenerator generated file. Do not edit.
#include "pch.h"
#include "NetworkCommonLibPch.h"
#include "MHLib/serialization/ISerializable.h"
#include <functional>
#include <utility>
#include <vector>
#include "IncludePacketAll.g.h"
#include "ServerPacketDispatch.g.h"
#include "IServerPacketHandler.g.h"

namespace Game
{
	namespace
	{
		using PacketFunction = std::function<bool(UINT64, NetworkCommonLib::CSerializableBufferView &, IServerPacketHandler &)>;

		// 본문 검증에 성공하면 등록된 수신 핸들러를 호출한다.
		// 결과(처리 성공·거절·형식 오류)는 g_pPacketCounters에 센다.
		template<typename TPacket, bool (IServerPacketHandler::*Handler)(UINT64, const TPacket &) noexcept>
		bool HandlePacket(UINT64 sessionId, NetworkCommonLib::CSerializableBufferView &message, IServerPacketHandler &handler) noexcept
		{
			SPacketCounters *pCounters = g_pPacketCounters;
			const auto index = static_cast<size_t>(TPacket::kPacketType);
			TPacket packet;
			if (!packet.Deserialize(message) || message.GetDataSize() != 0)
			{
				if (pCounters != nullptr)
				{
					pCounters->m_malformed[index].fetch_add(1, std::memory_order_relaxed);
				}
				return false;
			}
			const bool isHandled = (handler.*Handler)(sessionId, packet);
			if (pCounters != nullptr)
			{
				auto &counts = isHandled ? pCounters->m_handled : pCounters->m_rejected;
				counts[index].fetch_add(1, std::memory_order_relaxed);
			}
			return isHandled;
		}

		// 수신 방향의 패킷 핸들러를 opcode별로 한 번 등록한다.
		std::vector<PacketFunction> MakePacketFunctionTable()
		{
			std::vector<PacketFunction> funcTable(27);
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqLogin)] =
				HandlePacket<SReqLogin, &IServerPacketHandler::HandleReqLogin>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqSkill)] =
				HandlePacket<SReqSkill, &IServerPacketHandler::HandleReqSkill>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqMoveStart)] =
				HandlePacket<SReqMoveStart, &IServerPacketHandler::HandleReqMoveStart>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqMoveStop)] =
				HandlePacket<SReqMoveStop, &IServerPacketHandler::HandleReqMoveStop>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqRevive)] =
				HandlePacket<SReqRevive, &IServerPacketHandler::HandleReqRevive>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqWorldMove)] =
				HandlePacket<SReqWorldMove, &IServerPacketHandler::HandleReqWorldMove>;
			funcTable[static_cast<std::uint16_t>(EPacketType::ReqWorldMoveCompletion)] =
				HandlePacket<SReqWorldMoveCompletion, &IServerPacketHandler::HandleReqWorldMoveCompletion>;
			return funcTable;
		}

		const auto kFuncTable = MakePacketFunctionTable();

		// 패킷 종류별 처리 시간 측정 자리. 이름은 ToString(EPacketType)이다.
		PROFILE_INIT(s_profilePoints, EPacketType, kMaxPacketType + 1, ToString);

		void CountInvalidOpcode() noexcept
		{
			SPacketCounters *pCounters = g_pPacketCounters;
			if (pCounters != nullptr)
			{
				pCounters->m_invalidOpcode.fetch_add(1, std::memory_order_relaxed);
			}
		}
	}

	bool DispatchServerPacket(UINT64 sessionId, NetworkCommonLib::CSerializableBufferView &message,
		IServerPacketHandler &handler, std::uint16_t *outOpcode, std::chrono::steady_clock::duration *outElapsed) noexcept
	{
		std::uint16_t opcode = 0;
		message >> opcode;
		if (!message.IsValid())
		{
			CountInvalidOpcode();
			return false;
		}
		if (outOpcode != nullptr)
		{
			*outOpcode = opcode;
		}
		if (opcode >= kFuncTable.size() || !kFuncTable[opcode])
		{
			CountInvalidOpcode();
			return false;
		}
		std::chrono::steady_clock::duration elapsed{};
		bool isHandled = false;
		{
			PROFILE_SCOPE_ENUM(s_profilePoints, static_cast<EPacketType>(opcode), elapsed);
			isHandled = kFuncTable[opcode](sessionId, message, handler);
		}
		if (outElapsed != nullptr)
		{
			*outElapsed = elapsed;
		}
		return isHandled;
	}
}
