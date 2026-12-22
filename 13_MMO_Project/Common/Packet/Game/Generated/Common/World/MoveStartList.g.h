// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SNotiMoveStartList final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiMoveStartList;
		// 목록마다 담을 수 있는 최대 개수(스키마의 max)다. 넘으면 직렬화와 역직렬화가 실패한다.
		static constexpr std::size_t kMaxMoves = 42;

		std::vector<SMoveStartData> m_moves{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_moves.size() > kMaxMoves)
			{
				return false;
			}
			buffer << static_cast<std::uint16_t>(m_moves.size());
			for (const auto &element : m_moves)
			{
				buffer << element;
			}
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 24바이트다.
				std::uint16_t count{};
				buffer >> count;
				if (!buffer.IsValid() || count > kMaxMoves || count > buffer.GetDataSize() / 24)
				{
					return false;
				}
				m_moves.clear();
				m_moves.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					SMoveStartData element{};
					if (!buffer.IsValid() || !element.Deserialize(buffer))
					{
						return false;
					}
					m_moves.push_back(element);
				}
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 24바이트다.
				std::uint16_t count{};
				view >> count;
				if (!view.IsValid() || count > kMaxMoves || count > view.GetDataSize() / 24)
				{
					return false;
				}
				m_moves.clear();
				m_moves.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					SMoveStartData element{};
					if (!view.IsValid() || !element.Deserialize(view))
					{
						return false;
					}
					m_moves.push_back(element);
				}
			}
			return view.IsValid();
		}
	};
}
