// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SReqSkill final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::ReqSkill;
		// 목록마다 담을 수 있는 최대 개수(스키마의 max)다. 넘으면 직렬화와 역직렬화가 실패한다.
		static constexpr std::size_t kMaxTargetIds = 32;

		std::uint32_t m_requestId{};
		std::uint32_t m_skillId{};
		std::uint64_t m_targetId{};
		std::int32_t m_aimXCm{};
		std::int32_t m_aimYCm{};
		std::vector<std::uint64_t> m_targetIds{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_targetIds.size() > kMaxTargetIds)
			{
				return false;
			}
			buffer << m_requestId;
			buffer << m_skillId;
			buffer << m_targetId;
			buffer << m_aimXCm;
			buffer << m_aimYCm;
			buffer << static_cast<std::uint16_t>(m_targetIds.size());
			for (const auto &element : m_targetIds)
			{
				buffer << element;
			}
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer >> m_requestId;
			buffer >> m_skillId;
			buffer >> m_targetId;
			buffer >> m_aimXCm;
			buffer >> m_aimYCm;
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 8바이트다.
				std::uint16_t count{};
				buffer >> count;
				if (!buffer.IsValid() || count > kMaxTargetIds || count > buffer.GetDataSize() / 8)
				{
					return false;
				}
				m_targetIds.clear();
				m_targetIds.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					std::uint64_t element{};
					buffer >> element;
					if (!buffer.IsValid())
					{
						return false;
					}
					m_targetIds.push_back(element);
				}
			}
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view >> m_requestId;
			view >> m_skillId;
			view >> m_targetId;
			view >> m_aimXCm;
			view >> m_aimYCm;
			{
				// 개수가 최대 이하이고 남은 본문에 그만큼 들어 있는지 검사한 뒤에 할당한다. 원소 하나는 8바이트다.
				std::uint16_t count{};
				view >> count;
				if (!view.IsValid() || count > kMaxTargetIds || count > view.GetDataSize() / 8)
				{
					return false;
				}
				m_targetIds.clear();
				m_targetIds.reserve(count);
				for (std::uint16_t index = 0; index < count; ++index)
				{
					std::uint64_t element{};
					view >> element;
					if (!view.IsValid())
					{
						return false;
					}
					m_targetIds.push_back(element);
				}
			}
			return view.IsValid();
		}
	};

	struct SResSkill final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::ResSkill;

		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::Success) == 0u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::Rejected) == 1u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::InvalidLoginId) == 2u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::DuplicateLogin) == 3u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::UnknownSkill) == 4u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::SkillCooldown) == 5u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::SkillOutOfRange) == 6u);
		::GameData::EResultCode m_result{};
		std::uint32_t m_requestId{};
		std::uint32_t m_skillId{};
		std::int32_t m_originXCm{};
		std::int32_t m_originYCm{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			if (m_result != ::GameData::EResultCode::Success &&
				m_result != ::GameData::EResultCode::Rejected &&
				m_result != ::GameData::EResultCode::InvalidLoginId &&
				m_result != ::GameData::EResultCode::DuplicateLogin &&
				m_result != ::GameData::EResultCode::UnknownSkill &&
				m_result != ::GameData::EResultCode::SkillCooldown &&
				m_result != ::GameData::EResultCode::SkillOutOfRange)
			{
				return false;
			}
			buffer
				<< static_cast<std::uint8_t>(m_result)
				<< m_requestId
				<< m_skillId
				<< m_originXCm
				<< m_originYCm;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			{
				std::uint8_t value{};
				buffer >> value;
				const auto decoded = static_cast<::GameData::EResultCode>(value);
				if (!buffer.IsValid() ||
					(decoded != ::GameData::EResultCode::Success &&
					 decoded != ::GameData::EResultCode::Rejected &&
					 decoded != ::GameData::EResultCode::InvalidLoginId &&
					 decoded != ::GameData::EResultCode::DuplicateLogin &&
					 decoded != ::GameData::EResultCode::UnknownSkill &&
					 decoded != ::GameData::EResultCode::SkillCooldown &&
					 decoded != ::GameData::EResultCode::SkillOutOfRange))
				{
					return false;
				}
				m_result = decoded;
			}
			buffer >> m_requestId;
			buffer >> m_skillId;
			buffer >> m_originXCm;
			buffer >> m_originYCm;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			{
				std::uint8_t value{};
				view >> value;
				const auto decoded = static_cast<::GameData::EResultCode>(value);
				if (!view.IsValid() ||
					(decoded != ::GameData::EResultCode::Success &&
					 decoded != ::GameData::EResultCode::Rejected &&
					 decoded != ::GameData::EResultCode::InvalidLoginId &&
					 decoded != ::GameData::EResultCode::DuplicateLogin &&
					 decoded != ::GameData::EResultCode::UnknownSkill &&
					 decoded != ::GameData::EResultCode::SkillCooldown &&
					 decoded != ::GameData::EResultCode::SkillOutOfRange))
				{
					return false;
				}
				m_result = decoded;
			}
			view >> m_requestId;
			view >> m_skillId;
			view >> m_originXCm;
			view >> m_originYCm;
			return view.IsValid();
		}
	};

	struct SNotiSkill final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::NotiSkill;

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
