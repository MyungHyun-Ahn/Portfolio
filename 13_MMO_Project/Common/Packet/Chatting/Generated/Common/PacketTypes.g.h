// PacketGenerator generated file. Do not edit.
#pragma once

namespace Chatting
{
	enum class EPacketType : std::uint16_t
	{
		ChatServer = 0,
		ReqLogin = 1,
		ResLogin = 2,
		ReqSectorMove = 3,
		ResSectorMove = 4,
		ReqMessage = 5,
		ResMessage = 6,
		HeartbeatNoti = 7,
		MessageNoti = 8,
	};

	inline constexpr std::uint16_t kMaxPacketType = 8;

	// 패킷 종류의 이름. 로그·프로파일·지표 라벨에 쓴다. 모르는 값은 nullptr이다.
	[[nodiscard]]
	constexpr const char *ToString(EPacketType type) noexcept
	{
		switch (type)
		{
		case EPacketType::ReqLogin:
			return "ReqLogin";
		case EPacketType::ResLogin:
			return "ResLogin";
		case EPacketType::ReqSectorMove:
			return "ReqSectorMove";
		case EPacketType::ResSectorMove:
			return "ResSectorMove";
		case EPacketType::ReqMessage:
			return "ReqMessage";
		case EPacketType::ResMessage:
			return "ResMessage";
		case EPacketType::HeartbeatNoti:
			return "HeartbeatNoti";
		case EPacketType::MessageNoti:
			return "MessageNoti";
		default:
			return nullptr;
		}
	}
}
