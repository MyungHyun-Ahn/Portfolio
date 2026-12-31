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

	class IClientPacketHandler
	{
	public:
		virtual bool HandleResLogin(const SResLogin &packet) noexcept = 0;
		virtual bool HandleNotiMyCharacterStatus(const SNotiMyCharacterStatus &packet) noexcept = 0;
		virtual bool HandleResSkill(const SResSkill &packet) noexcept = 0;
		virtual bool HandleNotiSkill(const SNotiSkill &packet) noexcept = 0;
		virtual bool HandleNotiSkillCast(const SNotiSkillCast &packet) noexcept = 0;
		virtual bool HandleNotiSkillHit(const SNotiSkillHit &packet) noexcept = 0;
		virtual bool HandleNotiDespawn(const SNotiDespawn &packet) noexcept = 0;
		virtual bool HandleNotiDespawnList(const SNotiDespawnList &packet) noexcept = 0;
		virtual bool HandleNotiHpChange(const SNotiHpChange &packet) noexcept = 0;
		virtual bool HandleResMoveStart(const SResMoveStart &packet) noexcept = 0;
		virtual bool HandleNotiMoveStartList(const SNotiMoveStartList &packet) noexcept = 0;
		virtual bool HandleResMoveStop(const SResMoveStop &packet) noexcept = 0;
		virtual bool HandleNotiMoveStop(const SNotiMoveStop &packet) noexcept = 0;
		virtual bool HandleNotiMoveSync(const SNotiMoveSync &packet) noexcept = 0;
		virtual bool HandleResRevive(const SResRevive &packet) noexcept = 0;
		virtual bool HandleNotiSpawn(const SNotiSpawn &packet) noexcept = 0;
		virtual bool HandleNotiSpawnList(const SNotiSpawnList &packet) noexcept = 0;
		virtual bool HandleResWorldMove(const SResWorldMove &packet) noexcept = 0;
		virtual bool HandleResWorldMoveCompletion(const SResWorldMoveCompletion &packet) noexcept = 0;

	protected:
		virtual ~IClientPacketHandler() = default;
	};
}