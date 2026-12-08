#pragma once

namespace GameData::Server::GameCheck
{
	struct SGameCheckKeyRow
	{
		std::uint32_t m_keyId{};
		std::uint32_t m_value{};

		[[nodiscard]]
		std::uint32_t GetKeyId() const noexcept
		{
			return m_keyId;
		}

		[[nodiscard]]
		std::uint32_t GetValue() const noexcept
		{
			return m_value;
		}
	};

	namespace GameCheckKeyFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "GameCheckKey";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x2f, 0x32, 0x90, 0x39, 0x4e, 0x15, 0xec, 0xae, 0x29, 0x19, 0x05, 0x64, 0x37, 0xef, 0x1b, 0x8c,
			0xde, 0x7c, 0xa6, 0xde, 0xaf, 0x89, 0x2a, 0x5f, 0x85, 0xf4, 0xa6, 0xb9, 0x5e, 0x46, 0x2b, 0xe1,
		};
	}
}
