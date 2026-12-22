// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SMoveStartData final : public MHLib::serialization::ISerializable
	{
		std::uint64_t m_netEntityId{};
		std::int32_t m_startXCm{};
		std::int32_t m_startYCm{};
		std::int32_t m_destXCm{};
		std::int32_t m_destYCm{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_netEntityId
				<< m_startXCm
				<< m_startYCm
				<< m_destXCm
				<< m_destYCm;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_netEntityId
				>> m_startXCm
				>> m_startYCm
				>> m_destXCm
				>> m_destYCm;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_netEntityId
				>> m_startXCm
				>> m_startYCm
				>> m_destXCm
				>> m_destYCm;
			return view.IsValid();
		}
	};
}
