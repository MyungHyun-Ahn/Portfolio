// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiDespawnList final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiDespawnList;
		// 목록마다 담을 수 있는 최대 개수(스키마의 max)다. 넘으면 직렬화와 역직렬화가 실패한다.
		static constexpr std::size_t kMaxNetEntityIds = 126;

		std::vector<std::uint64_t> m_netEntityIds{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_netEntityIds.size() > kMaxNetEntityIds)
			{
				return false;
			}
			buffer << static_cast<std::uint16_t>(m_netEntityIds.size());
			for (const auto &element : m_netEntityIds)
			{
				buffer << element;
			}
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 8바이트다.
				std::uint16_t count{};
				buffer >> count;
				if (!buffer.IsValid() || count > kMaxNetEntityIds || count > buffer.GetDataSize() / 8)
				{
					return false;
				}
				m_netEntityIds.clear();
				m_netEntityIds.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					std::uint64_t element{};
					buffer >> element;
					if (!buffer.IsValid())
					{
						return false;
					}
					m_netEntityIds.push_back(element);
				}
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 8바이트다.
				std::uint16_t count{};
				view >> count;
				if (!view.IsValid() || count > kMaxNetEntityIds || count > view.GetDataSize() / 8)
				{
					return false;
				}
				m_netEntityIds.clear();
				m_netEntityIds.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					std::uint64_t element{};
					view >> element;
					if (!view.IsValid())
					{
						return false;
					}
					m_netEntityIds.push_back(element);
				}
			}
			return view.IsValid();
		}
	};
}
