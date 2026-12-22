// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiSkillHit final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiSkillHit;
		// 목록마다 담을 수 있는 최대 개수(스키마의 max)다. 넘으면 직렬화와 역직렬화가 실패한다.
		static constexpr std::size_t kMaxHits = 32;

		std::uint64_t m_casterId{};
		std::uint32_t m_requestId{};
		std::uint32_t m_skillId{};
		std::vector<SSkillHit> m_hits{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_hits.size() > kMaxHits)
			{
				return false;
			}
			buffer << m_casterId;
			buffer << m_requestId;
			buffer << m_skillId;
			buffer << static_cast<std::uint16_t>(m_hits.size());
			for (const auto &element : m_hits)
			{
				buffer << element;
			}
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer >> m_casterId;
			buffer >> m_requestId;
			buffer >> m_skillId;
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 16바이트다.
				std::uint16_t count{};
				buffer >> count;
				if (!buffer.IsValid() || count > kMaxHits || count > buffer.GetDataSize() / 16)
				{
					return false;
				}
				m_hits.clear();
				m_hits.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					SSkillHit element{};
					if (!buffer.IsValid() || !element.Deserialize(buffer))
					{
						return false;
					}
					m_hits.push_back(element);
				}
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view >> m_casterId;
			view >> m_requestId;
			view >> m_skillId;
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 16바이트다.
				std::uint16_t count{};
				view >> count;
				if (!view.IsValid() || count > kMaxHits || count > view.GetDataSize() / 16)
				{
					return false;
				}
				m_hits.clear();
				m_hits.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					SSkillHit element{};
					if (!view.IsValid() || !element.Deserialize(view))
					{
						return false;
					}
					m_hits.push_back(element);
				}
			}
			return view.IsValid();
		}
	};
}
