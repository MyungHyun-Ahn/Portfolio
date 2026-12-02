// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SResLogin;
	struct SNotiDespawn;
	struct SNotiSpawn;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler;

	[[nodiscard]]
	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept;
}
