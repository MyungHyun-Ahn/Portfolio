// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiSpawn final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiSpawn;

		std::unique_ptr<SObjectData> m_upObject{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_upObject == nullptr)
			{
				return false;
			}
			buffer
				<< *m_upObject;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			m_upObject = SObjectData::ReadFrom(buffer);
			if (m_upObject == nullptr)
			{
				return false;
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			m_upObject = SObjectData::ReadFrom(view);
			if (m_upObject == nullptr)
			{
				return false;
			}
			return view.IsValid();
		}
	};
}
