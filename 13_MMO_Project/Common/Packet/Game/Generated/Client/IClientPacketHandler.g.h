// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SResLogin;
	struct SResMoveStart;
	struct SNotiMoveStart;
	struct SResMoveStop;
	struct SNotiMoveStop;
	struct SNotiMoveSync;
	struct SNotiDespawn;
	struct SNotiSpawn;
	struct SResWorldMove;
	struct SResWorldMoveCompletion;

	class IClientPacketHandler
	{
	public:
		virtual bool HandleResLogin(const SResLogin &packet) noexcept = 0;
		virtual bool HandleResMoveStart(const SResMoveStart &packet) noexcept = 0;
		virtual bool HandleNotiMoveStart(const SNotiMoveStart &packet) noexcept = 0;
		virtual bool HandleResMoveStop(const SResMoveStop &packet) noexcept = 0;
		virtual bool HandleNotiMoveStop(const SNotiMoveStop &packet) noexcept = 0;
		virtual bool HandleNotiMoveSync(const SNotiMoveSync &packet) noexcept = 0;
		virtual bool HandleNotiDespawn(const SNotiDespawn &packet) noexcept = 0;
		virtual bool HandleNotiSpawn(const SNotiSpawn &packet) noexcept = 0;
		virtual bool HandleResWorldMove(const SResWorldMove &packet) noexcept = 0;
		virtual bool HandleResWorldMoveCompletion(const SResWorldMoveCompletion &packet) noexcept = 0;

	protected:
		virtual ~IClientPacketHandler() = default;
	};
}