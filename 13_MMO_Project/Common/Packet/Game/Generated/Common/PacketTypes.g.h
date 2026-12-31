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
		ReqMoveStop = 12,
		ResMoveStop = 13,
		NotiMoveStop = 14,
		NotiMoveSync = 15,
		ReqSkill = 16,
		ResSkill = 17,
		NotiSkillCast = 18,
		NotiSkill = 19,
		NotiSkillHit = 20,
		NotiSpawnList = 21,
		NotiDespawnList = 22,
		NotiMoveStartList = 23,
		NotiHpChange = 24,
		NotiMyCharacterStatus = 25,
		ReqRevive = 26,
		ResRevive = 27,
	};

	inline constexpr std::uint16_t kMaxPacketType = 27;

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
		case EPacketType::ReqMoveStop:
			return "ReqMoveStop";
		case EPacketType::ResMoveStop:
			return "ResMoveStop";
		case EPacketType::NotiMoveStop:
			return "NotiMoveStop";
		case EPacketType::NotiMoveSync:
			return "NotiMoveSync";
		case EPacketType::ReqSkill:
			return "ReqSkill";
		case EPacketType::ResSkill:
			return "ResSkill";
		case EPacketType::NotiSkillCast:
			return "NotiSkillCast";
		case EPacketType::NotiSkill:
			return "NotiSkill";
		case EPacketType::NotiSkillHit:
			return "NotiSkillHit";
		case EPacketType::NotiSpawnList:
			return "NotiSpawnList";
		case EPacketType::NotiDespawnList:
			return "NotiDespawnList";
		case EPacketType::NotiMoveStartList:
			return "NotiMoveStartList";
		case EPacketType::NotiHpChange:
			return "NotiHpChange";
		case EPacketType::NotiMyCharacterStatus:
			return "NotiMyCharacterStatus";
		case EPacketType::ReqRevive:
			return "ReqRevive";
		case EPacketType::ResRevive:
			return "ResRevive";
		default:
			return nullptr;
		}
	}
}
