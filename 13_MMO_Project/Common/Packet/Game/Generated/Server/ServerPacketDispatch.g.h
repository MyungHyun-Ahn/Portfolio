// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SReqLogin;
	struct SReqSkill;
	struct SReqMoveStart;
	struct SReqMoveStop;
	struct SReqRevive;
	struct SReqWorldMove;
	struct SReqWorldMoveCompletion;

	class IServerPacketHandler;

	// 패킷 수. 서버가 소유하고 g_pPacketCounters에 연결하면 생성 dispatch(수신)와 CServerPacketSender(송신)가 센다.
	struct SPacketCounters
	{
		std::array<std::atomic<UINT64>, kMaxPacketType + 1> 	m_handled{};			// 핸들러 처리 성공
		std::array<std::atomic<UINT64>, kMaxPacketType + 1> 	m_rejected{};			// 핸들러가 거절(false)
		std::array<std::atomic<UINT64>, kMaxPacketType + 1> 	m_malformed{};			// 본문 역직렬화 실패나 남는 바이트
		std::atomic<UINT64> 									m_invalidOpcode = 0;	// 읽지 못했거나 수신 표에 없는 opcode
		std::array<std::atomic<UINT64>, kMaxPacketType + 1> 	m_sent{};				// 송신 큐에 접수된 수(받는 사람마다 1)
	};

	// nullptr이면 세지 않는다. 서버 시작 전에 한 번 설정한다.
	inline SPacketCounters *g_pPacketCounters = nullptr;

	// outElapsed에는 패킷 처리(역직렬화와 핸들러) 시간을 쓴다. 처리 표에 없는 opcode면 쓰지 않는다.
	[[nodiscard]]
	bool DispatchServerPacket(UINT64 sessionId, NetworkCommonLib::CSerializableBufferView &message,
		IServerPacketHandler &handler, std::uint16_t *outOpcode = nullptr,
		std::chrono::steady_clock::duration *outElapsed = nullptr) noexcept;
}
