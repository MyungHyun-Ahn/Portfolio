#pragma once

namespace GameData::Client::Effect
{
	struct SEffectRow
	{
		std::uint32_t m_effectId{};
		std::string m_assetPath{};
		float m_offsetZCm{};
		float m_scaleX{};
		float m_scaleY{};
		float m_scaleZ{};
		float m_playbackRate{};
		std::uint32_t m_displayMs{};
		float m_artRadiusCm{};
		float m_artLengthCm{};
		float m_artWidthCm{};
		std::optional<std::string> m_beamEndParam{};

		[[nodiscard]]
		std::uint32_t GetEffectId() const noexcept
		{
			return m_effectId;
		}

		[[nodiscard]]
		const std::string& GetAssetPath() const noexcept
		{
			return m_assetPath;
		}

		[[nodiscard]]
		float GetOffsetZCm() const noexcept
		{
			return m_offsetZCm;
		}

		[[nodiscard]]
		float GetScaleX() const noexcept
		{
			return m_scaleX;
		}

		[[nodiscard]]
		float GetScaleY() const noexcept
		{
			return m_scaleY;
		}

		[[nodiscard]]
		float GetScaleZ() const noexcept
		{
			return m_scaleZ;
		}

		[[nodiscard]]
		float GetPlaybackRate() const noexcept
		{
			return m_playbackRate;
		}

		[[nodiscard]]
		std::uint32_t GetDisplayMs() const noexcept
		{
			return m_displayMs;
		}

		[[nodiscard]]
		float GetArtRadiusCm() const noexcept
		{
			return m_artRadiusCm;
		}

		[[nodiscard]]
		float GetArtLengthCm() const noexcept
		{
			return m_artLengthCm;
		}

		[[nodiscard]]
		float GetArtWidthCm() const noexcept
		{
			return m_artWidthCm;
		}

		[[nodiscard]]
		const std::optional<std::string>& GetBeamEndParam() const noexcept
		{
			return m_beamEndParam;
		}
	};

	namespace EffectFormat
	{
		inline constexpr std::uint16_t kFormatVersion = 1;
		inline constexpr std::uint8_t kTarget = 2;
		inline constexpr char kTableName[] = "Effect";
		inline constexpr std::uint8_t kSchemaHash[32] =
		{
			0x74, 0xcf, 0x04, 0xe2, 0xb6, 0xb2, 0x05, 0x4a, 0xe0, 0xaa, 0x65, 0xab, 0x7f, 0xfd, 0xf9, 0xe6,
			0x73, 0xd0, 0xde, 0x47, 0x0a, 0x06, 0x10, 0x6e, 0x55, 0xbc, 0xfe, 0x28, 0x02, 0x9a, 0x9a, 0xfc,
		};
	}
}
