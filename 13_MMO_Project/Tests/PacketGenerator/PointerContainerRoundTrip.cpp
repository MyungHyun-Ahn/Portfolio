#include "pch.h"
#include "NetworkCommonLibPch.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "IClientPacketHandler.g.h"
#include "ClientPacketDispatch.g.h"

namespace ServerNetworkLib
{
	// 이 시험은 실제 CSession을 링크하지 않고 기존 View 초기화 경계에 본문을 공급한다.
	class CSession
	{
	public:
		[[nodiscard]]
		static bool LoadTestBody(NetworkCommonLib::CSerializableBufferView &view,
			const NetworkCommonLib::CSerializableBuffer &source, int bodyBytes) noexcept
		{
			return view.tryInitHeapStorage(source.GetFullSize()) &&
				view.copy(source.GetContentBufferPtr(), source.GetHeaderSize(), bodyBytes);
		}
	};
}

namespace
{
	using GameData::EObjectType;
	using GameData::EResultCode;
	using NetworkCommonLib::CSerializableBuffer;
	using NetworkCommonLib::CSerializableBufferView;
	using Game::SCharacterObjectData;
	using Game::SMonsterObjectData;
	using Game::SNotiObjects;
	using Game::SObjectData;

	constexpr std::uint16_t kOpcode = 6;
	static_assert(SNotiObjects::kMaxObjects == 3);

	[[nodiscard]]
	std::unique_ptr<SObjectData> MakeCharacter(std::uint64_t id, const wchar_t *pNickname)
	{
		auto upData = std::make_unique<SCharacterObjectData>();
		upData->m_netEntityId = id;
		upData->m_xCm = -100;
		upData->m_yCm = 200;
		upData->m_isMoving = true;
		upData->m_destXCm = 300;
		upData->m_destYCm = -400;
		upData->m_nickname = pNickname;
		upData->m_hp = 80;
		upData->m_maxHp = 120;
		return upData;
	}

	[[nodiscard]]
	std::unique_ptr<SObjectData> MakeMonster(std::uint64_t id)
	{
		auto upData = std::make_unique<SMonsterObjectData>();
		upData->m_netEntityId = id;
		upData->m_monsterId = 7;
		upData->m_hp = 50;
		upData->m_maxHp = 100;
		return upData;
	}

	// 종류별 필드까지 같은지 본다. 이 시험에서 만들지 않는 종류는 다르다고 본다.
	[[nodiscard]]
	bool SameObject(const SObjectData &left, const SObjectData &right)
	{
		if (left.m_objectType != right.m_objectType || left.m_netEntityId != right.m_netEntityId || left.m_xCm != right.m_xCm ||
			left.m_yCm != right.m_yCm || left.m_isMoving != right.m_isMoving || left.m_destXCm != right.m_destXCm ||
			left.m_destYCm != right.m_destYCm)
		{
			return false;
		}
		if (left.m_objectType == EObjectType::Character)
		{
			const auto &leftCharacter = static_cast<const SCharacterObjectData &>(left);
			const auto &rightCharacter = static_cast<const SCharacterObjectData &>(right);
			return leftCharacter.m_nickname == rightCharacter.m_nickname && leftCharacter.m_hp == rightCharacter.m_hp &&
				leftCharacter.m_maxHp == rightCharacter.m_maxHp;
		}
		if (left.m_objectType != EObjectType::Monster)
		{
			return false;
		}
		const auto &leftMonster = static_cast<const SMonsterObjectData &>(left);
		const auto &rightMonster = static_cast<const SMonsterObjectData &>(right);
		return leftMonster.m_monsterId == rightMonster.m_monsterId && leftMonster.m_hp == rightMonster.m_hp &&
			leftMonster.m_maxHp == rightMonster.m_maxHp;
	}

	[[nodiscard]]
	bool Same(const SNotiObjects &left, const SNotiObjects &right)
	{
		if (left.m_result != right.m_result || left.m_suffix != right.m_suffix || left.m_objects.size() != right.m_objects.size())
		{
			return false;
		}
		for (std::size_t index = 0; index < left.m_objects.size(); ++index)
		{
			if (!SameObject(*left.m_objects[index], *right.m_objects[index]))
			{
				return false;
			}
		}
		return true;
	}

	// 패킷을 복사할 수 없으므로 핸들러 안에서 기대값과 비교한다.
	class CHandler final : public Game::IClientPacketHandler
	{
	public:
		explicit CHandler(const SNotiObjects *pExpected) noexcept
			: m_pExpected(pExpected)
		{
		}

		bool HandleNotiObjects(const SNotiObjects &packet) noexcept override
		{
			++m_calls;
			return m_pExpected != nullptr && Same(packet, *m_pExpected);
		}

		int m_calls = 0;

	private:
		const SNotiObjects *m_pExpected;
	};

	[[nodiscard]]
	std::shared_ptr<CSerializableBuffer> MakeWire(const SNotiObjects &packet)
	{
		auto spWire = CSerializableBuffer::MakeShared();
		*spWire << kOpcode << packet;
		return spWire->IsValid() ? spWire : nullptr;
	}

	// 버퍼 경로, View 경로, 디스패처 경로가 모두 같은 내용을 돌려주는지 본다.
	[[nodiscard]]
	bool CheckRoundTrip(const SNotiObjects &outgoing)
	{
		const auto spWire = MakeWire(outgoing);
		if (spWire == nullptr)
		{
			return false;
		}

		CSerializableBufferView view;
		std::uint16_t opcode = 0;
		SNotiObjects fromView;
		if (!ServerNetworkLib::CSession::LoadTestBody(view, *spWire, spWire->GetDataSize()))
		{
			return false;
		}
		view >> opcode;
		if (opcode != kOpcode || !fromView.Deserialize(view) || view.GetDataSize() != 0 || !Same(fromView, outgoing))
		{
			return false;
		}

		CHandler handler(&outgoing);
		if (!Game::DispatchClientPacket(*spWire, handler) || handler.m_calls != 1)
		{
			return false;
		}

		// 이미 값이 든 패킷에 읽어도 이전 내용이 남지 않는다.
		const auto spAgain = MakeWire(outgoing);
		SNotiObjects fromBuffer;
		fromBuffer.m_objects.push_back(MakeMonster(99));
		*spAgain >> opcode;
		return fromBuffer.Deserialize(*spAgain) && spAgain->GetDataSize() == 0 && Same(fromBuffer, outgoing);
	}

	// 본문을 그대로 넣었을 때 View 읽기와 디스패처가 모두 거절하는지 본다. 핸들러는 불리지 않아야 한다.
	[[nodiscard]]
	bool IsRejected(const CSerializableBuffer &body)
	{
		CSerializableBufferView view;
		std::uint16_t opcode = 0;
		SNotiObjects packet;
		if (!ServerNetworkLib::CSession::LoadTestBody(view, body, body.GetDataSize()))
		{
			return false;
		}
		view >> opcode;
		if (packet.Deserialize(view))
		{
			return false;
		}
		auto spCopy = CSerializableBuffer::MakeShared();
		CHandler handler(nullptr);
		return spCopy->Enqueue(body.GetContentBufferPtr(), body.GetDataSize()) &&
			!Game::DispatchClientPacket(*spCopy, handler) && handler.m_calls == 0;
	}

	[[nodiscard]]
	bool CheckSizes()
	{
		SNotiObjects packet;
		packet.m_result = EResultCode::Success;
		packet.m_suffix = 0x5678;
		if (!CheckRoundTrip(packet))
		{
			return false;
		}

		// 크기가 다른 종류를 섞어 최대 개수까지 담는다. 등록한 순서대로 읽힌다.
		packet.m_objects.push_back(MakeCharacter(1, L"BOT_00001"));
		packet.m_objects.push_back(MakeMonster(2));
		packet.m_objects.push_back(MakeCharacter(3, L"ABCDEFGHIJKLMNOPQRST"));
		if (!CheckRoundTrip(packet))
		{
			return false;
		}

		// 최대 개수를 넘거나 빈 포인터가 있으면 보내지 않는다.
		packet.m_objects.push_back(MakeMonster(4));
		if (packet.m_objects.size() != SNotiObjects::kMaxObjects + 1 || MakeWire(packet) != nullptr)
		{
			return false;
		}
		packet.m_objects.pop_back();
		packet.m_objects[1] = nullptr;
		return MakeWire(packet) == nullptr;
	}

	[[nodiscard]]
	bool CheckBadBodies()
	{
		SNotiObjects packet;
		packet.m_result = EResultCode::Success;
		packet.m_objects.push_back(MakeCharacter(1, L"BOT_00001"));
		packet.m_objects.push_back(MakeMonster(2));
		packet.m_suffix = 2;
		const auto spWire = MakeWire(packet);
		if (spWire == nullptr || !CheckRoundTrip(packet))
		{
			return false;
		}

		// 본문을 어디에서 자르든 거절한다. 개수 중간, 원소의 공통 필드와 종류별 필드 중간을 모두 지난다.
		auto spBad = CSerializableBuffer::MakeShared();
		for (int bytes = static_cast<int>(sizeof(kOpcode)); bytes < spWire->GetDataSize(); ++bytes)
		{
			spBad->Clear();
			if (!spBad->Enqueue(spWire->GetContentBufferPtr(), bytes) || !IsRejected(*spBad))
			{
				return false;
			}
		}

		// 개수가 최대보다 크면 뒤에 원소가 모두 있어도 거절한다.
		spBad->Clear();
		*spBad << kOpcode << std::uint8_t{0} << static_cast<std::uint16_t>(SNotiObjects::kMaxObjects + 1);
		for (std::uint64_t id = 1; id <= SNotiObjects::kMaxObjects + 1; ++id)
		{
			*spBad << *MakeMonster(id);
		}
		*spBad << std::uint16_t{2};
		if (!spBad->IsValid() || !IsRejected(*spBad))
		{
			return false;
		}

		// 모르는 객체 종류가 오면 거절한다.
		spBad->Clear();
		*spBad << kOpcode << std::uint8_t{0} << std::uint16_t{1} << std::uint8_t{255} << std::uint64_t{1} << std::uint64_t{0}
			<< std::uint8_t{0} << std::uint64_t{0} << std::uint16_t{2};
		return spBad->IsValid() && IsRejected(*spBad);
	}
}

int main(void)
{
	return CheckSizes() && CheckBadBodies() ? 0 : 1;
}
