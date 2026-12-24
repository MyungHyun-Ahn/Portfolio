#pragma once

namespace GameData::Client::Monster
{
	struct SMonsterRow
	{
		std::uint32_t m_monsterId{};
		std::uint32_t m_nameStringId{};
		std::optional<std::string> m_meshAssetPath{};
		std::uint32_t m_scalePercent{};
		std::uint32_t m_hitRadiusCm{};
		std::uint32_t m_moveSpeedCmPerSec{};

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

		[[nodiscard]]
		std::uint32_t GetHitRadiusCm() const noexcept
		{
			return m_hitRadiusCm;
		}

		[[nodiscard]]
		std::uint32_t GetMoveSpeedCmPerSec() const noexcept
		{
			return m_moveSpeedCmPerSec;
		}
	};

	namespace MonsterFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Monster";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x69, 0x10, 0x86, 0x24, 0x3b, 0xd1, 0x19, 0x32, 0x8b, 0xff, 0xdf, 0x78, 0xfd, 0x8a, 0x4a, 0xd7,
			0x38, 0xc1, 0xd7, 0xd4, 0x6b, 0x3e, 0x9e, 0xff, 0xb5, 0x96, 0x2b, 0x23, 0xe4, 0x7c, 0x9b, 0x76,
		};
	}
}
