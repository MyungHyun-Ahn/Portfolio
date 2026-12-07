// 손으로 쓰는 패킷 타입이다. PacketGenerator가 만들지 않으며, 스키마의 ptr 필드가 이 헤더를 참조한다.
// NotiSpawn은 객체 종류마다 내용이 달라서 기반 타입의 포인터로 담는다.
// 전송 순서: 객체 종류(uint8) → 공통 필드 → 종류별 필드.
// 공통 필드: NetEntityId(uint64), X·Y(int32 cm), 이동 중 여부(uint8 0/1), 목적지 X·Y(int32 cm).
#pragma once

namespace Game
{
	// 모든 객체 종류가 함께 보내는 값이다. 종류별 값은 이 타입을 상속해 뒤에 덧붙인다.
	// 파생 타입의 이름은 S<EObjectType 값 이름>ObjectData로 통일한다. (SCharacterObjectData, SMonsterObjectData, SPropObjectData)
	struct SObjectData : public MHLib::serialization::ISerializable
	{
		// 맨 앞의 객체 종류를 읽어 그 종류의 객체를 만들고 나머지를 읽는다.
		// 모르는 종류이거나 읽기에 실패하면 빈 포인터를 반환한다.
		template<typename TInput>
		[[nodiscard]]
		static std::unique_ptr<SObjectData> ReadFrom(TInput &input) noexcept;

		[[nodiscard]]
		bool Serialize(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer << static_cast<std::uint8_t>(m_objectType) << m_netEntityId << m_xCm << m_yCm << static_cast<std::uint8_t>(m_isMoving)
				<< m_destXCm << m_destYCm;
			return buffer.IsValid() && writeExtra(buffer);
		}

		// 이미 종류가 정해진 객체에 읽는다. 받은 종류가 이 객체의 종류와 다르면 실패한다.
		[[nodiscard]]
		bool Deserialize(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override final
		{
			std::uint8_t objectType{};
			buffer >> objectType;
			return buffer.IsValid() && static_cast<::GameData::EObjectType>(objectType) == m_objectType &&
				readCommon(buffer) && readExtra(buffer);
		}

		const ::GameData::EObjectType m_objectType;
		std::uint64_t m_netEntityId{};
		std::int32_t m_xCm{};
		std::int32_t m_yCm{};
		// 이동 중이면 목적지로 이어서 시뮬레이션한다. 멈춰 있으면 목적지는 쓰지 않는다.
		bool m_isMoving{};
		std::int32_t m_destXCm{};
		std::int32_t m_destYCm{};

	protected:
		explicit SObjectData(::GameData::EObjectType objectType) noexcept
			: m_objectType(objectType)
		{
		}

		// 종류별 필드를 공통 필드 뒤에 쓰고 읽는다. 읽기는 송신 버퍼와 수신 View 두 입력을 모두 받는다.
		[[nodiscard]]
		virtual bool writeExtra(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept = 0;
		[[nodiscard]]
		virtual bool readExtra(NetworkCommonLib::CSerializableBuffer &buffer) noexcept = 0;
		[[nodiscard]]
		virtual bool readExtra(NetworkCommonLib::CSerializableBufferView &view) noexcept = 0;

	private:
		template<typename TInput>
		[[nodiscard]]
		bool readCommon(TInput &input) noexcept
		{
			std::uint8_t isMoving{};
			input >> m_netEntityId >> m_xCm >> m_yCm >> isMoving >> m_destXCm >> m_destYCm;
			if (!input.IsValid() || isMoving > 1)
			{
				return false;
			}
			m_isMoving = isMoving == 1;
			return true;
		}
	};

	struct SCharacterObjectData final : public SObjectData
	{
		SCharacterObjectData() noexcept
			: SObjectData(::GameData::EObjectType::Character)
		{
		}

		std::wstring m_nickname;

	private:
		bool writeExtra(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer << m_nickname;
			return buffer.IsValid();
		}

		bool readExtra(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer >> m_nickname;
			return buffer.IsValid();
		}

		bool readExtra(NetworkCommonLib::CSerializableBufferView &view) noexcept override
		{
			view >> m_nickname;
			return view.IsValid();
		}
	};

	struct SMonsterObjectData final : public SObjectData
	{
		SMonsterObjectData() noexcept
			: SObjectData(::GameData::EObjectType::Monster)
		{
		}

		// Monster 테이블의 키다. 받는 쪽은 이 값으로 이름과 메시를 찾는다.
		std::uint32_t m_monsterId{};

	private:
		bool writeExtra(NetworkCommonLib::CSerializableBuffer &buffer) const noexcept override
		{
			buffer << m_monsterId;
			return buffer.IsValid();
		}

		bool readExtra(NetworkCommonLib::CSerializableBuffer &buffer) noexcept override
		{
			buffer >> m_monsterId;
			return buffer.IsValid();
		}

		bool readExtra(NetworkCommonLib::CSerializableBufferView &view) noexcept override
		{
			view >> m_monsterId;
			return view.IsValid();
		}
	};

	template<typename TInput>
	std::unique_ptr<SObjectData> SObjectData::ReadFrom(TInput &input) noexcept
	{
		std::uint8_t objectType{};
		input >> objectType;
		if (!input.IsValid())
		{
			return nullptr;
		}

		// 객체 종류를 추가하면 여기에 그 종류의 타입을 만드는 분기를 더한다.
		std::unique_ptr<SObjectData> upData;
		switch (static_cast<::GameData::EObjectType>(objectType))
		{
		case ::GameData::EObjectType::Character:
			upData.reset(new (std::nothrow) SCharacterObjectData);
			break;
		case ::GameData::EObjectType::Monster:
			upData.reset(new (std::nothrow) SMonsterObjectData);
			break;
		default:
			return nullptr;
		}

		if (upData == nullptr || !upData->readCommon(input) || !upData->readExtra(input))
		{
			return nullptr;
		}
		return upData;
	}
}
