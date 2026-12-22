// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SResLogin;
	struct SResSkill;
	struct SNotiSkill;
	struct SNotiSkillCast;
	struct SNotiSkillHit;
	struct SNotiDespawn;
	struct SNotiDespawnList;
	struct SResMoveStart;
	struct SNotiMoveStart;
	struct SNotiMoveStartList;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SNotiSpawn;
	struct SNotiSpawnList;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler;

	[[nodiscard]]
	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept;
}
