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
}
