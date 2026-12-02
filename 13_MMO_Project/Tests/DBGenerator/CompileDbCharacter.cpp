#include <type_traits>

#include "../../Database/Generated/Server/IncludeDbAll.h"

using Database::GameDB::Player::SDbCharacter;
using Database::GameDB::Player::SDbCharacterPtr;
using Database::GameDB::Player::SDbCharacterUPtr;
using Database::GameDB::Player::SDbCharacterWPtr;

static_assert(std::is_same_v<SDbCharacterUPtr, std::unique_ptr<SDbCharacter>>);
static_assert(std::is_same_v<SDbCharacterPtr, std::shared_ptr<SDbCharacter>>);
static_assert(std::is_same_v<SDbCharacterWPtr, std::weak_ptr<SDbCharacter>>);
static_assert(std::is_aggregate_v<SDbCharacter>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_characterId), std::uint64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_accountId), std::uint64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_lastLogoutMap), std::optional<std::uint32_t>>);
static_assert(!SDbCharacter{}.m_lastLogoutMap.has_value());
static_assert(std::is_same_v<decltype(SDbCharacter::m_currentHp), std::int64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_maxHp), std::int64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_attack), std::int64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_defense), std::int64_t>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_moveSpeedCmPerSecond), std::int64_t>);

constexpr SDbCharacter kSavedCharacter{7, 11, 123, 37, 5'000'000'000LL, 5'000'000'001LL, 5'000'000'002LL, 5'000'000'003LL};
static_assert(kSavedCharacter.m_characterId == 7);
static_assert(kSavedCharacter.m_accountId == 11);
static_assert(kSavedCharacter.m_lastLogoutMap.value() == 123);
static_assert(kSavedCharacter.m_currentHp == 37);
static_assert(kSavedCharacter.m_currentHp - 38 < 0);
static_assert(kSavedCharacter.m_maxHp == 5'000'000'000LL);
static_assert(kSavedCharacter.m_attack == 5'000'000'001LL);
static_assert(kSavedCharacter.m_defense == 5'000'000'002LL);
static_assert(kSavedCharacter.m_moveSpeedCmPerSecond == 5'000'000'003LL);
