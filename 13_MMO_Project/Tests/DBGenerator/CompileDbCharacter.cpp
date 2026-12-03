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
static_assert(std::is_same_v<decltype(SDbCharacter::m_nickname), std::wstring>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_createDt), std::chrono::sys_time<std::chrono::milliseconds>>);
static_assert(std::is_same_v<decltype(SDbCharacter::m_updateDt), std::chrono::sys_time<std::chrono::milliseconds>>);

// std::wstring 멤버가 있어 상수 객체로 둘 수 없으므로 상수 평가 안에서 만들고 확인한다.
constexpr bool IsSavedCharacterCopied()
{
	const SDbCharacter saved{7, 11, 123, 37, 5'000'000'000LL, 5'000'000'001LL, 5'000'000'002LL, 5'000'000'003LL,
		L"BOT_00001", std::chrono::sys_time<std::chrono::milliseconds>{std::chrono::milliseconds{1'700'000'000'000LL}},
		std::chrono::sys_time<std::chrono::milliseconds>{std::chrono::milliseconds{1'700'000'000'123LL}}};
	return saved.m_characterId == 7 && saved.m_accountId == 11 && saved.m_lastLogoutMap.value() == 123 &&
		saved.m_currentHp == 37 && saved.m_currentHp - 38 < 0 && saved.m_maxHp == 5'000'000'000LL &&
		saved.m_attack == 5'000'000'001LL && saved.m_defense == 5'000'000'002LL &&
		saved.m_moveSpeedCmPerSecond == 5'000'000'003LL && saved.m_nickname == L"BOT_00001" &&
		saved.m_updateDt - saved.m_createDt == std::chrono::milliseconds{123};
}
static_assert(IsSavedCharacterCopied());
