#pragma once

namespace Game
{
	struct SCharacterData;
}

namespace GameServer
{
	class CCharacter final
	{
	public:
		explicit CCharacter(Database::GameDB::Player::SDbCharacterUPtr upRecord) noexcept;
		~CCharacter();

		[[nodiscard]]
		Game::SCharacterData GetCharacterData() const noexcept;

	private:
		Database::GameDB::Player::SDbCharacterUPtr m_upRecord;
	};
}