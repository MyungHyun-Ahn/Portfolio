#pragma once

namespace GameData::Client::Localization
{
	struct SStringRow
	{
		std::uint32_t m_stringId{};
		std::string m_ko{};
		std::string m_en{};

		[[nodiscard]]
		std::uint32_t GetStringId() const noexcept
		{
			return m_stringId;
		}

		[[nodiscard]]
		const std::string& GetKo() const noexcept
		{
			return m_ko;
		}

		[[nodiscard]]
		const std::string& GetEn() const noexcept
		{
			return m_en;
		}
	};

	namespace StringFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "String";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x9e, 0xcd, 0x69, 0x1c, 0xc0, 0xc2, 0x64, 0x50, 0xdf, 0xc2, 0x19, 0x99, 0x49, 0xd9, 0x55, 0xfc,
			0x81, 0xd9, 0x6c, 0xa9, 0x8f, 0xfe, 0x19, 0x83, 0x27, 0xb4, 0x6b, 0x64, 0x87, 0x30, 0xfc, 0x1c,
		};
	}
}
