// PacketGenerator generated file. Do not edit.
#pragma once

#include "IClientPacketHandler.g.h"

namespace Game
{
	struct SReqLogin;
	struct SReqWorldMove;
	struct SReqWorldMoveCompletion;

	[[nodiscard]] std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqLogin(
		const SReqLogin &packet) noexcept;
	[[nodiscard]] std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMove(
		const SReqWorldMove &packet) noexcept;
	[[nodiscard]] std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMoveCompletion(
		const SReqWorldMoveCompletion &packet) noexcept;

	class GameClient : public ClientNetworkLib::CClient, private IClientPacketHandler
	{
	public:
		[[nodiscard]] bool SendReqLogin(
			const std::wstring &loginId) noexcept;
		[[nodiscard]] bool SendReqWorldMove(
			std::uint32_t mapId,
			std::uint64_t instanceId) noexcept;
		[[nodiscard]] bool SendReqWorldMoveCompletion() noexcept;


	protected:
		using ClientNetworkLib::CClient::CClient;

	private:
		bool onRecv(NetworkCommonLib::CSerializableBuffer &message) noexcept override final;
		bool HandleResLogin(const SResLogin &packet) noexcept override final;
		bool HandleNotiDespawn(const SNotiDespawn &packet) noexcept override final;
		bool HandleNotiSpawn(const SNotiSpawn &packet) noexcept override final;
		bool HandleResWorldMove(const SResWorldMove &packet) noexcept override final;
		bool HandleResWorldMoveCompletion(const SResWorldMoveCompletion &packet) noexcept override final;

#include "GameClientMembers.inc"
	};
}
