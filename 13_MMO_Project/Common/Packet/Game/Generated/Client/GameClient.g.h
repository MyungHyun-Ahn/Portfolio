// PacketGenerator generated file. Do not edit.
#pragma once

#include "IClientPacketHandler.g.h"

namespace Game
{
	struct SReqLogin;
	struct SReqSkill;
	struct SReqMoveStart;
	struct SReqMoveStop;
	struct SReqRevive;
	struct SReqWorldMove;
	struct SReqWorldMoveCompletion;

	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqLogin(
		const SReqLogin &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqSkill(
		const SReqSkill &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqMoveStart(
		const SReqMoveStart &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqMoveStop(
		const SReqMoveStop &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqRevive(
		const SReqRevive &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMove(
		const SReqWorldMove &packet) noexcept;
	[[nodiscard]]
	std::shared_ptr<NetworkCommonLib::CSerializableBuffer> MakePacketReqWorldMoveCompletion(
		const SReqWorldMoveCompletion &packet) noexcept;

	class GameClient : public ClientNetworkLib::CClient, private IClientPacketHandler
	{
	public:
		[[nodiscard]]
		bool SendReqLogin(
			const std::wstring &loginId) noexcept;
		[[nodiscard]]
		bool SendReqSkill(
			std::uint32_t requestId,
			std::uint32_t skillId,
			std::uint64_t targetId,
			std::int32_t aimXCm,
			std::int32_t aimYCm,
			const std::vector<std::uint64_t> &targetIds) noexcept;
		[[nodiscard]]
		bool SendReqMoveStart(
			std::int32_t destXCm,
			std::int32_t destYCm,
			std::int32_t clientXCm,
			std::int32_t clientYCm) noexcept;
		[[nodiscard]]
		bool SendReqMoveStop(
			std::int32_t clientXCm,
			std::int32_t clientYCm) noexcept;
		[[nodiscard]]
		bool SendReqRevive(
			std::uint8_t useItem) noexcept;
		[[nodiscard]]
		bool SendReqWorldMove(
			std::uint32_t mapId,
			std::uint64_t instanceId) noexcept;
		[[nodiscard]]
		bool SendReqWorldMoveCompletion() noexcept;


	protected:
		using ClientNetworkLib::CClient::CClient;

	private:
		bool onRecv(NetworkCommonLib::CSerializableBuffer &message) noexcept override final;
		bool HandleResLogin(const SResLogin &packet) noexcept override final;
		bool HandleNotiMyCharacterStatus(const SNotiMyCharacterStatus &packet) noexcept override final;
		bool HandleResSkill(const SResSkill &packet) noexcept override final;
		bool HandleNotiSkill(const SNotiSkill &packet) noexcept override final;
		bool HandleNotiSkillCast(const SNotiSkillCast &packet) noexcept override final;
		bool HandleNotiSkillHit(const SNotiSkillHit &packet) noexcept override final;
		bool HandleNotiDespawn(const SNotiDespawn &packet) noexcept override final;
		bool HandleNotiDespawnList(const SNotiDespawnList &packet) noexcept override final;
		bool HandleNotiHpChange(const SNotiHpChange &packet) noexcept override final;
		bool HandleResMoveStart(const SResMoveStart &packet) noexcept override final;
		bool HandleNotiMoveStartList(const SNotiMoveStartList &packet) noexcept override final;
		bool HandleResMoveStop(const SResMoveStop &packet) noexcept override final;
		bool HandleNotiMoveStop(const SNotiMoveStop &packet) noexcept override final;
		bool HandleNotiMoveSync(const SNotiMoveSync &packet) noexcept override final;
		bool HandleResRevive(const SResRevive &packet) noexcept override final;
		bool HandleNotiSpawn(const SNotiSpawn &packet) noexcept override final;
		bool HandleNotiSpawnList(const SNotiSpawnList &packet) noexcept override final;
		bool HandleResWorldMove(const SResWorldMove &packet) noexcept override final;
		bool HandleResWorldMoveCompletion(const SResWorldMoveCompletion &packet) noexcept override final;

#include "GameClientMembers.inc"
	};
}
