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
	struct SResMoveStart;
	struct SNotiMoveStart;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SNotiSpawn;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler;

	[[nodiscard]]
	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept;
}
