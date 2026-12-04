// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	enum class EPacketType : std::uint16_t
	{
		ReqLogin = 1,
		ResLogin = 2,
		ReqWorldMove = 3,
		ResWorldMove = 4,
		ReqWorldMoveCompletion = 5,
		ResWorldMoveCompletion = 6,
		NotiSpawn = 7,
		NotiDespawn = 8,
		ReqMoveStart = 9,
		ResMoveStart = 10,
		NotiMoveStart = 11,
		ReqMoveStop = 12,
		ResMoveStop = 13,
		NotiMoveStop = 14,
		NotiMoveSync = 15,
	};

	inline constexpr std::uint16_t kMaxPacketType = 15;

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
		case EPacketType::ReqWorldMove:
			return "ReqWorldMove";
		case EPacketType::ResWorldMove:
			return "ResWorldMove";
		case EPacketType::ReqWorldMoveCompletion:
			return "ReqWorldMoveCompletion";
		case EPacketType::ResWorldMoveCompletion:
			return "ResWorldMoveCompletion";
		case EPacketType::NotiSpawn:
			return "NotiSpawn";
		case EPacketType::NotiDespawn:
			return "NotiDespawn";
		case EPacketType::ReqMoveStart:
			return "ReqMoveStart";
		case EPacketType::ResMoveStart:
			return "ResMoveStart";
		case EPacketType::NotiMoveStart:
			return "NotiMoveStart";
		case EPacketType::ReqMoveStop:
			return "ReqMoveStop";
		case EPacketType::ResMoveStop:
			return "ResMoveStop";
		case EPacketType::NotiMoveStop:
			return "NotiMoveStop";
		case EPacketType::NotiMoveSync:
			return "NotiMoveSync";
		default:
			return nullptr;
		}
	}
}
