// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SResLogin;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler;

	[[nodiscard]]
	bool DispatchClientPacket(NetworkCommonLib::CSerializableBuffer &message, IClientPacketHandler &handler) noexcept;
}
