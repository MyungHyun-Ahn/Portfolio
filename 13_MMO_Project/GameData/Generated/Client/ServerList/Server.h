#pragma once

namespace GameData::Client::ServerList
{
	struct SServerRow
	{
		std::uint32_t m_serverId{};
		std::string m_name{};
		std::string m_ip{};
		std::uint32_t m_port{};

		[[nodiscard]]
		std::uint32_t GetServerId() const noexcept
		{
			return m_serverId;
		}

		[[nodiscard]]
		const std::string& GetName() const noexcept
		{
			return m_name;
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
			0xdd, 0x11, 0xe7, 0x10, 0x57, 0x7c, 0x87, 0x0a, 0xe1, 0xd4, 0x12, 0x27, 0xda, 0xd8, 0xbe, 0x03,
			0xd8, 0x6d, 0xda, 0xaf, 0x4d, 0xa9, 0xbe, 0x05, 0x8c, 0x86, 0xec, 0xc0, 0x23, 0xf1, 0x7d, 0x3d,
		};
	}
}
