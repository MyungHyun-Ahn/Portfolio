// PacketGenerator generated file. Do not edit.
#pragma once

namespace Game
{
	struct SReqWorldMove final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::ReqWorldMove;

		std::uint32_t m_mapId{};
		std::uint64_t m_instanceId{};

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer
				<< m_mapId
				<< m_instanceId;
			return buffer.IsValid();
		}

		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer
				>> m_mapId
				>> m_instanceId;
			return buffer.IsValid();
		}

		// 수신 View에서 패킷 본문을 바로 읽는다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBufferView &view) noexcept
		{
			view
				>> m_mapId
				>> m_instanceId;
			return view.IsValid();
		}
	};

	struct SResWorldMove final : public MHLib::serialization::ISerializable
	{
		static constexpr EPacketType kPacketType = EPacketType::ResWorldMove;

		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::Success) == 0u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::Rejected) == 1u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::InvalidLoginId) == 2u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::DuplicateLogin) == 3u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::UnknownSkill) == 4u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::SkillCooldown) == 5u);
		static_assert(static_cast<std::uint32_t>(::GameData::EResultCode::SkillOutOfRange) == 6u);
		::GameData::EResultCode m_result{};
		std::uint32_t m_mapId{};
		std::uint64_t m_instanceId{};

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
				<< m_mapId
				<< m_instanceId;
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
			buffer >> m_mapId;
			buffer >> m_instanceId;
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
			view >> m_mapId;
			view >> m_instanceId;
			return view.IsValid();
		}
	};
}
