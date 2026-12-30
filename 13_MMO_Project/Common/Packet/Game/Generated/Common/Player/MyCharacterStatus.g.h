// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiMyCharacterStatus final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiMyCharacterStatus;

		std::uint32_t m_hp{};
		std::uint32_t m_maxHp{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_hp
				<< m_maxHp;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_hp
				>> m_maxHp;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_hp
				>> m_maxHp;
			return view.IsValid();
		}
	};
}
