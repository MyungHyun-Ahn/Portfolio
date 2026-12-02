#include "pch.h"
#include "NetworkCommonLibPch.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "IClientPacketHandler.g.h"
#include "ClientPacketDispatch.g.h"
#include "../../Database/Generated/Server/IncludeDbAll.h"
#include "../../Database/Generated/Server/DbPacketConversions.h"

namespace ServerNetworkLib
{
	// 이 시험 타깃은 게임 서버를 링크하지 않고 실제 수신 View에 바이트를 공급한다.
	class CSession
	{
	public:
		[[nodiscard]]
		static bool LoadView(NetworkCommonLib::CSerializableBufferView &view,
			const NetworkCommonLib::CSerializableBuffer &buffer) noexcept
		{
			return view.tryInitHeapStorage(buffer.GetFullSize()) &&
				view.copy(buffer.GetContentBufferPtr(), buffer.GetHeaderSize(), buffer.GetDataSize());
		}
	};
}

namespace
{
	using GameData::EResultCode;
	using NetworkCommonLib::CSerializableBuffer;
	using NetworkCommonLib::CSerializableBufferView;
	using Database::GameDB::Player::SDbCharacter;
	using Database::GameDB::Player::ToCharacterData;

	class CLoginHandler final : public Game::IClientPacketHandler
	{
	public:
		bool HandleResLogin(const Game::SResLogin &packet) noexcept override
		{
			++m_calls;
			m_packet = packet;
			return true;
		}
		bool HandleResWorldMove(const Game::SResWorldMove &packet) noexcept override
		{
			++m_worldMoveCalls;
			m_worldMove = packet;
			return true;
		}

		bool HandleResWorldMoveCompletion(const Game::SResWorldMoveCompletion &) noexcept override
		{
			return true;
		}
		bool HandleNotiSpawn(const Game::SNotiSpawn &packet) noexcept override
		{
			++m_spawnCalls;
			if (packet.m_upObject->m_objectType != GameData::EObjectType::Character)
			{
				return false;
			}
			const auto &character = static_cast<const Game::SCharacterObjectData &>(*packet.m_upObject);
			m_spawnNetEntityId = character.m_netEntityId;
			m_spawnXCm = character.m_xCm;
			m_spawnYCm = character.m_yCm;
			m_spawnNickname = character.m_nickname;
			return true;
		}
		bool HandleNotiDespawn(const Game::SNotiDespawn &packet) noexcept override
		{
			m_despawnNetEntityId = packet.m_netEntityId;
			return true;
		}

		int m_calls = 0;
		int m_spawnCalls = 0;
		std::uint64_t m_spawnNetEntityId = 0;
		std::int32_t m_spawnXCm = 0;
		std::int32_t m_spawnYCm = 0;
		std::wstring m_spawnNickname;
		std::uint64_t m_despawnNetEntityId = 0;
		Game::SResLogin m_packet{};
		int m_worldMoveCalls = 0;
		Game::SResWorldMove m_worldMove{};
	};

	[[nodiscard]]
	bool CheckRequest() noexcept
	{
		Game::SReqLogin outgoing;
		outgoing.m_loginId = L"123";
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << static_cast<std::uint16_t>(Game::SReqLogin::kPacketType) << outgoing;
		constexpr std::array<unsigned char, 12> kExpected{1, 0, 3, 0, 0, 0, '1', 0, '2', 0, '3', 0};
		CSerializableBufferView view;
		if (!spBuffer->IsValid() || spBuffer->GetDataSize() != static_cast<int>(kExpected.size()) ||
			std::memcmp(spBuffer->GetContentBufferPtr(), kExpected.data(), kExpected.size()) != 0 ||
			!ServerNetworkLib::CSession::LoadView(view, *spBuffer))
		{
			return false;
		}
		std::uint16_t opcode{};
		view >> opcode;
		Game::SReqLogin decoded;
		return opcode == 1 && decoded.Deserialize(view) && view.GetDataSize() == 0 && decoded.m_loginId == L"123";
	}

	[[nodiscard]]
	bool CheckResponse(EResultCode code, const Game::SCharacterData &characterData) noexcept
	{
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		Game::SResLogin outgoing;
		outgoing.m_result = code;
		outgoing.m_characterData = characterData;
		*spBuffer << static_cast<std::uint16_t>(Game::SResLogin::kPacketType) << outgoing;
		CLoginHandler handler;
		return spBuffer->IsValid() && spBuffer->GetDataSize() == 15 && Game::DispatchClientPacket(*spBuffer, handler) &&
			handler.m_calls == 1 && handler.m_packet.m_result == code &&
			handler.m_packet.m_characterData.m_characterId == characterData.m_characterId &&
			handler.m_packet.m_characterData.m_lastLogoutMap == characterData.m_lastLogoutMap;
	}

	[[nodiscard]]
	bool CheckUndefinedResult() noexcept
	{
		constexpr std::uint8_t kUndefinedResult = 0xff;
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		Game::SResLogin outgoing;
		outgoing.m_result = static_cast<EResultCode>(kUndefinedResult);
		*spBuffer << std::uint16_t{2} << outgoing;
		if (spBuffer->IsValid() || spBuffer->GetDataSize() != 2)
		{
			return false;
		}
		spBuffer->Clear();
		*spBuffer << std::uint16_t{2} << kUndefinedResult << std::uint64_t{1001} << std::uint32_t{12};
		CSerializableBufferView view;
		if (!ServerNetworkLib::CSession::LoadView(view, *spBuffer))
		{
			return false;
		}
		std::uint16_t opcode{};
		view >> opcode;
		Game::SResLogin decoded;
		CLoginHandler handler;
		return opcode == 2 && !decoded.Deserialize(view) && view.GetDataSize() == 12 &&
			!Game::DispatchClientPacket(*spBuffer, handler) && handler.m_calls == 0;
	}

	[[nodiscard]]
	bool CheckWorldMoveResponse() noexcept
	{
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		constexpr std::uint32_t kMapId = 17;
		constexpr std::uint64_t kInstanceId = 0x0102030405060708;
		*spBuffer << std::uint16_t{4} << std::uint8_t{0} << kMapId << kInstanceId;
		CLoginHandler handler;
		return spBuffer->IsValid() && spBuffer->GetDataSize() == 15 && Game::DispatchClientPacket(*spBuffer, handler) &&
			handler.m_calls == 0 && handler.m_worldMoveCalls == 1 && handler.m_worldMove.m_result == EResultCode::Success &&
			handler.m_worldMove.m_mapId == kMapId && handler.m_worldMove.m_instanceId == kInstanceId;
	}
}

namespace
{
	// 객체 종류가 맨 앞에 오고, 공통 필드 뒤에 종류별 필드(닉네임)가 붙는다.
	[[nodiscard]]
	bool CheckSpawn() noexcept
	{
		auto upCharacter = std::make_unique<Game::SCharacterObjectData>();
		upCharacter->m_netEntityId = 0x0102030405060708;
		upCharacter->m_xCm = 125;
		upCharacter->m_yCm = -250;
		upCharacter->m_nickname = L"42";
		Game::SNotiSpawn outgoing;
		outgoing.m_upObject = std::move(upCharacter);
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << static_cast<std::uint16_t>(Game::SNotiSpawn::kPacketType) << outgoing;
		constexpr std::array<unsigned char, 27> kExpected{7, 0, 1, 8, 7, 6, 5, 4, 3, 2, 1, 125, 0, 0, 0, 0x06, 0xff, 0xff, 0xff,
			2, 0, 0, 0, '4', 0, '2', 0};
		CSerializableBufferView view;
		if (!spBuffer->IsValid() || spBuffer->GetDataSize() != static_cast<int>(kExpected.size()) ||
			std::memcmp(spBuffer->GetContentBufferPtr(), kExpected.data(), kExpected.size()) != 0 ||
			!ServerNetworkLib::CSession::LoadView(view, *spBuffer))
		{
			return false;
		}

		// 서버 수신 View 경로와 클라이언트 디스패치 경로가 같은 내용을 읽는다.
		std::uint16_t opcode{};
		view >> opcode;
		Game::SNotiSpawn decoded;
		if (opcode != 7 || !decoded.Deserialize(view) || view.GetDataSize() != 0 ||
			decoded.m_upObject->m_objectType != GameData::EObjectType::Character ||
			static_cast<const Game::SCharacterObjectData &>(*decoded.m_upObject).m_nickname != L"42")
		{
			return false;
		}
		CLoginHandler handler;
		if (!Game::DispatchClientPacket(*spBuffer, handler) || handler.m_spawnCalls != 1 ||
			handler.m_spawnNetEntityId != 0x0102030405060708 || handler.m_spawnXCm != 125 || handler.m_spawnYCm != -250 ||
			handler.m_spawnNickname != L"42")
		{
			return false;
		}

		// 빈 포인터는 보내지 않고, 모르는 객체 종류는 핸들러를 부르지 않고 거절한다.
		spBuffer->Clear();
		*spBuffer << std::uint16_t{7} << Game::SNotiSpawn{};
		if (spBuffer->IsValid())
		{
			return false;
		}
		spBuffer->Clear();
		*spBuffer << std::uint16_t{7} << std::uint8_t{0xff} << std::uint64_t{1} << std::int32_t{0} << std::int32_t{0};
		CLoginHandler unknown;
		return spBuffer->IsValid() && !Game::DispatchClientPacket(*spBuffer, unknown) && unknown.m_spawnCalls == 0;
	}
}

int main(void)
{
	return CheckRequest() && CheckResponse(EResultCode::Success, ToCharacterData(SDbCharacter{1001, 91, 12})) &&
		CheckResponse(EResultCode::Success, ToCharacterData(SDbCharacter{1002, 92, std::nullopt})) &&
		CheckResponse(EResultCode::Rejected, Game::SCharacterData{}) &&
		CheckResponse(EResultCode::InvalidLoginId, Game::SCharacterData{}) &&
		CheckResponse(EResultCode::DuplicateLogin, Game::SCharacterData{}) && CheckUndefinedResult() && CheckWorldMoveResponse() &&
		CheckSpawn() ? 0 : 1;
}
