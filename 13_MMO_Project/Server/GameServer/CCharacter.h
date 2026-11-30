#pragma once

namespace Game
{
	struct SCharacterData;
}

namespace GameServer
{
	class CCharacter final : public CObject
	{
	public:
		explicit CCharacter(Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept;
		~CCharacter() override;

		[[nodiscard]]
		Game::SCharacterData GetCharacterData() const noexcept;

	private:
		Database::GameDB::Player::SDbCharacterUPtr m_upRecord;
	};
}