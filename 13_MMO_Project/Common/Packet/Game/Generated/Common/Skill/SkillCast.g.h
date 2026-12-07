// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiSkillCast final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiSkillCast;

		std::uint64_t m_casterId{};
		std::uint32_t m_skillId{};
		std::int32_t m_originXCm{};
		std::int32_t m_originYCm{};
		std::int32_t m_aimXCm{};
		std::int32_t m_aimYCm{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_casterId
				<< m_skillId
				<< m_originXCm
				<< m_originYCm
				<< m_aimXCm
				<< m_aimYCm;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_casterId
				>> m_skillId
				>> m_originXCm
				>> m_originYCm
				>> m_aimXCm
				>> m_aimYCm;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_casterId
				>> m_skillId
				>> m_originXCm
				>> m_originYCm
				>> m_aimXCm
				>> m_aimYCm;
			return view.IsValid();
		}
	};
}
