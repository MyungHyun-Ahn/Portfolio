#pragma once

namespace GameData::Client::Monster
{
	struct SMonsterRow
	{
		std::uint32_t m_monsterId{};
		std::uint32_t m_nameStringId{};
		std::optional<std::string> m_meshAssetPath{};
		std::uint32_t m_scalePercent{};

		[[nodiscard]]
		std::uint32_t GetMonsterId() const noexcept
		{
			return m_monsterId;
		}

		[[nodiscard]]
		std::uint32_t GetNameStringId() const noexcept
		{
			return m_nameStringId;
		}

		[[nodiscard]]
		const std::optional<std::string>& GetMeshAssetPath() const noexcept
		{
			return m_meshAssetPath;
		}

		[[nodiscard]]
		std::uint32_t GetScalePercent() const noexcept
		{
			return m_scalePercent;
		}
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x32, 0x8c, 0x10, 0xd2, 0x27, 0x2d, 0xde, 0xc8, 0x61, 0xce, 0xf8, 0xb0, 0x73, 0xf9, 0x50, 0x67,
			0xb8, 0x15, 0x01, 0x01, 0x68, 0xf3, 0x3c, 0x37, 0x17, 0x02, 0xa1, 0xb5, 0xb4, 0x28, 0x28, 0x95,
		};
	}
}
