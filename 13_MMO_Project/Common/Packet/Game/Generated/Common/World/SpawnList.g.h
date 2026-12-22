// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiSpawnList final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiSpawnList;
		// 목록마다 담을 수 있는 최대 개수(스키마의 max)다. 넘으면 직렬화와 역직렬화가 실패한다.
		static constexpr std::size_t kMaxObjects = 14;

		std::vector<std::unique_ptr<SObjectData>> m_objects{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_objects.size() > kMaxObjects)
			{
				return false;
			}
			buffer << static_cast<std::uint16_t>(m_objects.size());
			for (const auto &upElement : m_objects)
			{
				if (upElement == nullptr)
				{
					return false;
				}
				buffer << *upElement;
			}
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 1바이트 이상이다.
				std::uint16_t count{};
				buffer >> count;
				if (!buffer.IsValid() || count > kMaxObjects || count > buffer.GetDataSize() / 1)
				{
					return false;
				}
				m_objects.clear();
				m_objects.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					auto upElement = SObjectData::ReadFrom(buffer);
					if (upElement == nullptr)
					{
						return false;
					}
					m_objects.push_back(std::move(upElement));
				}
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 1바이트 이상이다.
				std::uint16_t count{};
				view >> count;
				if (!view.IsValid() || count > kMaxObjects || count > view.GetDataSize() / 1)
				{
					return false;
				}
				m_objects.clear();
				m_objects.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					auto upElement = SObjectData::ReadFrom(view);
					if (upElement == nullptr)
					{
						return false;
					}
					m_objects.push_back(std::move(upElement));
				}
			}
			return view.IsValid();
		}
	};
}
