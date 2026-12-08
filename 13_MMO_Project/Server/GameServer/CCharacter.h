#pragma once

namespace GameServer
{
	class CCharacter final : public CObject
	{
	public:
		CCharacter(PlayerId playerId, Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept;
		~CCharacter() override;

		[[nodiscard]]
		PlayerId GetPlayerId() const noexcept;
		[[nodiscard]]
		Game::SCharacterData GetCharacterData() const noexcept;
		[[nodiscard]]
		const Database::GameDB::Player::SDbCharacter &GetRecord() const noexcept;

		[[nodiscard]]
		Game::SObjectDataUPtr MakeSpawnData() const override;

		// 이 캐릭터의 스킬 상태와 스킬 요청 처리를 맡는다.
		[[nodiscard]]
		CSkillManager &GetSkillManager() noexcept;

	private:
		// 캐릭터의 이동 속도는 기록의 값이다.
		[[nodiscard]]
		double getMoveSpeedCmPerSecond() const noexcept override;

	private:
		const PlayerId 								m_playerId;
		Database::GameDB::Player::SDbCharacterUPtr 	m_upRecord;
		CSkillManager 								m_skillManager;
	};
}