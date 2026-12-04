// PacketGenerator generated file. Do not edit.
#pragma once

namespace WorldServer
{
	enum class EPacketType : std::uint16_t
	{
		ReqAdd = 1,
		ResAdd = 2,
		ReqMove = 3,
		ResMove = 4,
		ReqChange = 5,
		ResChange = 6,
	};

	inline constexpr std::uint16_t kMaxPacketType = 6;

	// 패킷 종류의 이름. 로그·프로파일·지표 라벨에 쓴다. 모르는 값은 nullptr이다.
	[[nodiscard]]
	constexpr const char *ToString(EPacketType type) noexcept
	{
		switch (type)
		{
		case EPacketType::ReqAdd:
			return "ReqAdd";
		case EPacketType::ResAdd:
			return "ResAdd";
		case EPacketType::ReqMove:
			return "ReqMove";
		case EPacketType::ResMove:
			return "ResMove";
		case EPacketType::ReqChange:
			return "ReqChange";
		case EPacketType::ResChange:
			return "ResChange";
		default:
			return nullptr;
		}
	}
}
