// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiMoveSync final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiMoveSync;

		std::uint64_t m_netEntityId{};
		std::int32_t m_xCm{};
		std::int32_t m_yCm{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_netEntityId
				<< m_xCm
				<< m_yCm;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_netEntityId
				>> m_xCm
				>> m_yCm;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_netEntityId
				>> m_xCm
				>> m_yCm;
			return view.IsValid();
		}
	};
}
