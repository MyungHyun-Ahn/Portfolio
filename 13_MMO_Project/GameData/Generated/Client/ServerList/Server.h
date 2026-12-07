#pragma once

namespace GameData::Client::ServerList
{
	struct SServerRow
	{
		std::uint32_t m_serverId{};
		std::uint32_t m_nameStringId{};
		std::string m_ip{};
		std::uint32_t m_port{};

		[[nodiscard]]
		std::uint32_t GetServerId() const noexcept
		{
			return m_serverId;
		}

		[[nodiscard]]
		std::uint32_t GetNameStringId() const noexcept
		{
			return m_nameStringId;
		}

		[[nodiscard]]
		const std::string& GetIp() const noexcept
		{
			return m_ip;
		}

		[[nodiscard]]
		std::uint32_t GetPort() const noexcept
		{
			return m_port;
		}
	};

	namespace ServerFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Server";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0xc5, 0x51, 0x59, 0xcf, 0x96, 0xdb, 0x55, 0x77, 0xcd, 0x85, 0xa2, 0x88, 0x81, 0x1e, 0xe8, 0x7b,
			0xe0, 0x08, 0xa6, 0x81, 0x3a, 0xf4, 0x48, 0x9a, 0xb7, 0xf5, 0x84, 0x1b, 0x95, 0x59, 0x73, 0x9f,
		};
	}
}
