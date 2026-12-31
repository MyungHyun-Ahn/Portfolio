#pragma once

namespace GameData::Server::Global
{
	struct SGlobalKeyRow
	{
		std::uint32_t m_keyId{};
		std::optional<std::uint32_t> m_serverValue{};

		[[nodiscard]]
		std::uint32_t GetKeyId() const noexcept
		{
			return m_keyId;
		}

		[[nodiscard]]
		const std::optional<std::uint32_t>& GetServerValue() const noexcept
		{
			return m_serverValue;
		}
	};

	namespace GlobalKeyFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 1;
		inline constexpr char kTableName[] = "GlobalKey";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x6a, 0x85, 0x67, 0xe5, 0xb3, 0xd7, 0x7c, 0x6e, 0xd1, 0x2b, 0x3e, 0x7b, 0xcd, 0xc7, 0x58, 0x9b,
			0x5e, 0x99, 0xe8, 0xf4, 0xf6, 0xee, 0xdd, 0xb0, 0x35, 0xf4, 0x5f, 0x94, 0x8e, 0x56, 0xae, 0x40,
		};
	}
}
