#pragma once

namespace GameData::Client::Global
{
	struct SGlobalKeyRow
	{
		std::uint32_t m_keyId{};
		std::optional<std::uint32_t> m_clientValue{};

		[[nodiscard]]
		std::uint32_t GetKeyId() const noexcept
		{
			return m_keyId;
		}

		[[nodiscard]]
		const std::optional<std::uint32_t>& GetClientValue() const noexcept
		{
			return m_clientValue;
		}
	};

	namespace GlobalKeyFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "GlobalKey";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xb3, 0xda, 0x73, 0x0e, 0xde, 0x95, 0xf6, 0x10, 0xbe, 0xce, 0x73, 0x50, 0x46, 0xb4, 0xec, 0x91,
			0xa6, 0x5f, 0xfe, 0x1c, 0xc7, 0xb1, 0x9e, 0xd7, 0x71, 0x88, 0x16, 0xae, 0xcc, 0x25, 0xe3, 0x0c,
		};
	}
}
