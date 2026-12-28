// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiHpChange final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiHpChange;

		std::uint64_t m_netEntityId{};
		std::uint32_t m_hp{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_netEntityId
				<< m_hp;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_netEntityId
				>> m_hp;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_netEntityId
				>> m_hp;
			return view.IsValid();
		}
	};
}
