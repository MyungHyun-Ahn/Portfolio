// DBGenerator 생성 파일. 직접 수정하지 않는다.
// 원본: YamlSchema/GameDB/Player/Character.yaml
#pragma once

namespace Database::GameDB::Player
{
struct SDbCharacter
{
	std::uint64_t m_characterId{};
	std::uint64_t m_accountId{};
	std::optional<std::uint32_t> m_lastLogoutMap{};
	std::int64_t m_currentHp{};
	std::int64_t m_maxHp{};
	std::int64_t m_attack{};
	std::int64_t m_defense{};
	std::int64_t m_moveSpeedCmPerSecond{};
	std::wstring m_nickname{};
	std::chrono::sys_time<std::chrono::milliseconds> m_createDt{};
	std::chrono::sys_time<std::chrono::milliseconds> m_updateDt{};
};

using SDbCharacterUPtr = std::unique_ptr<SDbCharacter>;
using SDbCharacterPtr = std::shared_ptr<SDbCharacter>;
using SDbCharacterWPtr = std::weak_ptr<SDbCharacter>;
}
