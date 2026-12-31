// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SReqLogin;
	struct SReqSkill;
	struct SReqMoveStart;
	struct SReqMoveStop;
	struct SReqRevive;
	struct SReqWorldMove;
	struct SReqWorldMoveCompletion;

	class IServerPacketHandler
	{
	public:
		virtual bool HandleReqLogin(UINT64 sessionId, const SReqLogin &packet) noexcept = 0;
		virtual bool HandleReqSkill(UINT64 sessionId, const SReqSkill &packet) noexcept = 0;
		virtual bool HandleReqMoveStart(UINT64 sessionId, const SReqMoveStart &packet) noexcept = 0;
		virtual bool HandleReqMoveStop(UINT64 sessionId, const SReqMoveStop &packet) noexcept = 0;
		virtual bool HandleReqRevive(UINT64 sessionId, const SReqRevive &packet) noexcept = 0;
		virtual bool HandleReqWorldMove(UINT64 sessionId, const SReqWorldMove &packet) noexcept = 0;
		virtual bool HandleReqWorldMoveCompletion(UINT64 sessionId, const SReqWorldMoveCompletion &packet) noexcept = 0;

	protected:
		virtual ~IServerPacketHandler() = default;
	};
}