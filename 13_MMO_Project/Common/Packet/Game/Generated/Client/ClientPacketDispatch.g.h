// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SResLogin;
	struct SNotiMyCharacterStatus;
	struct SResSkill;
	struct SNotiSkill;
	struct SNotiSkillCast;
	struct SNotiSkillHit;
	struct SNotiDespawn;
	struct SNotiDespawnList;
	struct SNotiHpChange;
	struct SResMoveStart;
	struct SNotiMoveStartList;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SResRevive;
	struct SNotiSpawn;
	struct SNotiSpawnList;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler;

	[[nodiscard]]
	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept;
}
