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
			m_spawnHp = character.m_hp;
			m_spawnMaxHp = character.m_maxHp;
			m_spawnIsMoving = character.m_isMoving;
			m_spawnDestXCm = character.m_destXCm;
			m_spawnDestYCm = character.m_destYCm;
			return true;
		}
		bool HandleNotiDespawn(const Game::SNotiDespawn &packet) noexcept override
		{
			m_despawnNetEntityId = packet.m_netEntityId;
			return true;
		}
		// 원소가 unique_ptr라 패킷을 복사할 수 없으므로 ID만 남긴다.
		bool HandleNotiSpawnList(const Game::SNotiSpawnList &packet) noexcept override
		{
			for (const auto &upObject : packet.m_objects)
			{
				m_spawnListIds.push_back(upObject->m_netEntityId);
			}
			return true;
		}
		bool HandleNotiDespawnList(const Game::SNotiDespawnList &packet) noexcept override
		{
			m_despawnListIds = packet.m_netEntityIds;
			return true;
		}
		bool HandleNotiMoveStartList(const Game::SNotiMoveStartList &packet) noexcept override
		{
			++m_moveCalls;
			m_moveStartList = packet;
			return true;
		}
		bool HandleResMoveStart(const Game::SResMoveStart &packet) noexcept override
		{
			++m_moveCalls;
			m_resMoveStart = packet;
			return true;
		}
		bool HandleResMoveStop(const Game::SResMoveStop &packet) noexcept override
		{
			++m_moveCalls;
			m_resMoveStop = packet;
			return true;
		}
		bool HandleNotiMoveStop(const Game::SNotiMoveStop &packet) noexcept override
		{
			++m_moveCalls;
			m_notiMoveStop = packet;
			return true;
		}
		bool HandleNotiMoveSync(const Game::SNotiMoveSync &packet) noexcept override
		{
			++m_moveCalls;
			m_notiMoveSync = packet;
			return true;
		}
		bool HandleNotiHpChange(const Game::SNotiHpChange &packet) noexcept override
		{
			m_notiHpChange = packet;
			return true;
		}
		bool HandleNotiMyCharacterStatus(const Game::SNotiMyCharacterStatus &packet) noexcept override
		{
			m_notiMyCharacterStatus = packet;
			return true;
		}
		bool HandleResRevive(const Game::SResRevive &packet) noexcept override
		{
			m_resRevive = packet;
			return true;
		}
		bool HandleResSkill(const Game::SResSkill &packet) noexcept override
		{
			++m_skillCalls;
			m_resSkill = packet;
			return true;
		}
		bool HandleNotiSkillCast(const Game::SNotiSkillCast &packet) noexcept override
		{
			++m_skillCalls;
			m_notiSkillCast = packet;
			return true;
		}
		bool HandleNotiSkill(const Game::SNotiSkill &packet) noexcept override
		{
			++m_skillCalls;
			m_notiSkill = packet;
			return true;
		}
		bool HandleNotiSkillHit(const Game::SNotiSkillHit &packet) noexcept override
		{
			++m_skillCalls;
			m_notiSkillHit = packet;
			return true;
		}

		int m_calls = 0;
		int m_spawnCalls = 0;
		std::uint64_t m_spawnNetEntityId = 0;
		std::int32_t m_spawnXCm = 0;
		std::int32_t m_spawnYCm = 0;
		std::wstring m_spawnNickname;
		std::uint32_t m_spawnHp = 0;
		std::uint32_t m_spawnMaxHp = 0;
		bool m_spawnIsMoving = false;
		std::int32_t m_spawnDestXCm = 0;
		std::int32_t m_spawnDestYCm = 0;
		std::uint64_t m_despawnNetEntityId = 0;
		std::vector<std::uint64_t> m_spawnListIds;
		std::vector<std::uint64_t> m_despawnListIds;
		Game::SNotiMoveStartList m_moveStartList{};
		int m_moveCalls = 0;
		Game::SResMoveStart m_resMoveStart{};
		Game::SResMoveStop m_resMoveStop{};
		Game::SNotiMoveStop m_notiMoveStop{};
		Game::SNotiMoveSync m_notiMoveSync{};
		Game::SNotiHpChange m_notiHpChange{};
		Game::SNotiMyCharacterStatus m_notiMyCharacterStatus{};
		Game::SResRevive m_resRevive{};
		int m_skillCalls = 0;
		Game::SResSkill m_resSkill{};
		Game::SNotiSkillCast m_notiSkillCast{};
		Game::SNotiSkill m_notiSkill{};
		Game::SNotiSkillHit m_notiSkillHit{};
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
	// 객체 종류가 맨 앞에 오고, 공통 필드(이동 상태 포함) 뒤에 종류별 필드(닉네임, 체력, 최대 체력)가 붙는다.
	[[nodiscard]]
	bool CheckSpawn() noexcept
	{
		auto upCharacter = std::make_unique<Game::SCharacterObjectData>();
		upCharacter->m_netEntityId = 0x0102030405060708;
		upCharacter->m_xCm = 125;
		upCharacter->m_yCm = -250;
		upCharacter->m_isMoving = true;
		upCharacter->m_destXCm = -375;
		upCharacter->m_destYCm = 500;
		upCharacter->m_nickname = L"42";
		upCharacter->m_hp = 80;
		upCharacter->m_maxHp = 300;
		Game::SNotiSpawn outgoing;
		outgoing.m_upObject = std::move(upCharacter);
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << static_cast<std::uint16_t>(Game::SNotiSpawn::kPacketType) << outgoing;
		constexpr std::array<unsigned char, 44> kExpected{7, 0, 1, 8, 7, 6, 5, 4, 3, 2, 1, 125, 0, 0, 0, 0x06, 0xff, 0xff, 0xff,
			1, 0x89, 0xfe, 0xff, 0xff, 0xf4, 0x01, 0, 0, 2, 0, 0, 0, '4', 0, '2', 0, 80, 0, 0, 0, 0x2c, 0x01, 0, 0};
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
			decoded.m_upObject->m_objectType != GameData::EObjectType::Character)
		{
			return false;
		}
		const auto &character = static_cast<const Game::SCharacterObjectData &>(*decoded.m_upObject);
		if (character.m_nickname != L"42" || character.m_hp != 80 || character.m_maxHp != 300)
		{
			return false;
		}
		CLoginHandler handler;
		if (!Game::DispatchClientPacket(*spBuffer, handler) || handler.m_spawnCalls != 1 ||
			handler.m_spawnNetEntityId != 0x0102030405060708 || handler.m_spawnXCm != 125 || handler.m_spawnYCm != -250 ||
			handler.m_spawnNickname != L"42" || !handler.m_spawnIsMoving || handler.m_spawnDestXCm != -375 ||
			handler.m_spawnDestYCm != 500 || handler.m_spawnHp != 80 || handler.m_spawnMaxHp != 300)
		{
			return false;
		}

		// 이동 중 여부는 0 또는 1만 받는다.
		spBuffer->Clear();
		*spBuffer << std::uint16_t{7} << std::uint8_t{1} << std::uint64_t{1} << std::int32_t{0} << std::int32_t{0} << std::uint8_t{2} <<
			std::int32_t{0} << std::int32_t{0} << std::uint32_t{0} << std::uint32_t{1} << std::uint32_t{1};
		CLoginHandler invalidMoving;
		if (!spBuffer->IsValid() || Game::DispatchClientPacket(*spBuffer, invalidMoving) || invalidMoving.m_spawnCalls != 0)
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

	// 몬스터는 공통 필드 뒤에 MonsterId가 붙는다.
	[[nodiscard]]
	bool CheckMonsterSpawn() noexcept
	{
		auto upMonster = std::make_unique<Game::SMonsterObjectData>();
		upMonster->m_netEntityId = 0x0102030405060708;
		upMonster->m_xCm = 3000;
		upMonster->m_yCm = -3000;
		upMonster->m_monsterId = 2;
		upMonster->m_hp = 30;
		upMonster->m_maxHp = 150;
		Game::SNotiSpawn outgoing;
		outgoing.m_upObject = std::move(upMonster);
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << static_cast<std::uint16_t>(Game::SNotiSpawn::kPacketType) << outgoing;
		// opcode, 종류 2, 공통 필드, MonsterId, 체력, 최대 체력
		constexpr std::array<unsigned char, 40> kExpected{7, 0, 2, 8, 7, 6, 5, 4, 3, 2, 1, 0xb8, 0x0b, 0, 0, 0x48, 0xf4, 0xff, 0xff,
			0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 30, 0, 0, 0, 150, 0, 0, 0};
		CSerializableBufferView view;
		if (!spBuffer->IsValid() || spBuffer->GetDataSize() != static_cast<int>(kExpected.size()) ||
			std::memcmp(spBuffer->GetContentBufferPtr(), kExpected.data(), kExpected.size()) != 0 ||
			!ServerNetworkLib::CSession::LoadView(view, *spBuffer))
		{
			return false;
		}

		std::uint16_t opcode{};
		view >> opcode;
		Game::SNotiSpawn decoded;
		if (opcode != 7 || !decoded.Deserialize(view) || view.GetDataSize() != 0 ||
			decoded.m_upObject->m_objectType != GameData::EObjectType::Monster)
		{
			return false;
		}
		const auto &monster = static_cast<const Game::SMonsterObjectData &>(*decoded.m_upObject);
		return monster.m_netEntityId == 0x0102030405060708 && monster.m_xCm == 3000 && monster.m_yCm == -3000 &&
			!monster.m_isMoving && monster.m_monsterId == 2 && monster.m_hp == 30 && monster.m_maxHp == 150;
	}

	// 목록 패킷을 직렬화해 헤더를 포함한 크기를 확인하고 디스패처로 읽는다.
	template<typename TPacket>
	[[nodiscard]]
	bool DispatchList(const TPacket &packet, int fullSize, CLoginHandler &handler) noexcept
	{
		auto spBuffer = CSerializableBuffer::MakeShared();
		*spBuffer << static_cast<std::uint16_t>(TPacket::kPacketType) << packet;
		return spBuffer->IsValid() && spBuffer->GetFullSize() == fullSize && Game::DispatchClientPacket(*spBuffer, handler);
	}

	// 목록 패킷 3종은 최대 개수까지 담아도 패킷 최대 크기(1024바이트)에 들어가고, 담은 순서대로 읽힌다.
	[[nodiscard]]
	bool CheckFullLists()
	{
		CLoginHandler handler;
		std::vector<std::uint64_t> ids;

		// 가장 큰 객체는 닉네임이 20자인 캐릭터다. 헤더 5 + opcode 2 + 개수 2 + 78 x 13
		Game::SNotiSpawnList spawnList;
		for (std::uint64_t id = 1; id <= Game::SNotiSpawnList::kMaxObjects; ++id)
		{
			auto upCharacter = std::make_unique<Game::SCharacterObjectData>();
			upCharacter->m_netEntityId = id;
			upCharacter->m_nickname = L"ABCDEFGHIJKLMNOPQRST";
			spawnList.m_objects.push_back(std::move(upCharacter));
			ids.push_back(id);
		}
		if (!DispatchList(spawnList, 1023, handler) || handler.m_spawnListIds != ids)
		{
			return false;
		}

		// 9 + 8 x 126
		Game::SNotiDespawnList despawnList;
		for (std::uint64_t id = 1; id <= Game::SNotiDespawnList::kMaxNetEntityIds; ++id)
		{
			despawnList.m_netEntityIds.push_back(id);
		}
		if (!DispatchList(despawnList, 1017, handler) || handler.m_despawnListIds != despawnList.m_netEntityIds)
		{
			return false;
		}

		// 9 + 24 x 42
		Game::SNotiMoveStartList moveStartList;
		for (std::uint64_t id = 1; id <= Game::SNotiMoveStartList::kMaxMoves; ++id)
		{
			Game::SMoveStartData move;
			move.m_netEntityId = id;
			move.m_startXCm = 1;
			move.m_startYCm = -2;
			move.m_destXCm = 3;
			move.m_destYCm = -static_cast<std::int32_t>(id);
			moveStartList.m_moves.push_back(move);
		}
		if (!DispatchList(moveStartList, 1017, handler) || handler.m_moveStartList.m_moves.size() != moveStartList.m_moves.size())
		{
			return false;
		}
		for (std::size_t index = 0; index < moveStartList.m_moves.size(); ++index)
		{
			const auto &sent = moveStartList.m_moves[index];
			const auto &received = handler.m_moveStartList.m_moves[index];
			if (received.m_netEntityId != sent.m_netEntityId || received.m_startXCm != sent.m_startXCm ||
				received.m_startYCm != sent.m_startYCm || received.m_destXCm != sent.m_destXCm || received.m_destYCm != sent.m_destYCm)
			{
				return false;
			}
		}
		return true;
	}

	// 스폰 통지 하나를 직렬화해 기대 바이트와 비교하고, 수신 View 경로로 다시 읽어 돌려준다.
	template<std::size_t N>
	[[nodiscard]]
	std::unique_ptr<Game::SObjectData> RoundTripSpawn(std::unique_ptr<Game::SObjectData> upObject,
		const std::array<unsigned char, N> &expected)
	{
		Game::SNotiSpawn outgoing;
		outgoing.m_upObject = std::move(upObject);
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}
		*spBuffer << static_cast<std::uint16_t>(Game::SNotiSpawn::kPacketType) << outgoing;
		CSerializableBufferView view;
		if (!spBuffer->IsValid() || spBuffer->GetDataSize() != static_cast<int>(N) ||
			std::memcmp(spBuffer->GetContentBufferPtr(), expected.data(), N) != 0 || !ServerNetworkLib::CSession::LoadView(view, *spBuffer))
		{
			return nullptr;
		}
		std::uint16_t opcode{};
		view >> opcode;
		Game::SNotiSpawn decoded;
		if (opcode != 7 || !decoded.Deserialize(view) || view.GetDataSize() != 0)
		{
			return nullptr;
		}
		return std::move(decoded.m_upObject);
	}

	// 스킬 효과 객체 둘의 스폰 통지다. 지속 범위는 조준점을, 투사체는 이동 상태(목적지)를 싣는다.
	[[nodiscard]]
	bool CheckSkillEffectSpawns()
	{
		auto upArea = std::make_unique<Game::SAreaEffectObjectData>();
		upArea->m_netEntityId = 0x0102030405060708;
		upArea->m_xCm = 1000;
		upArea->m_yCm = -2000;
		upArea->m_casterId = 0x1112131415161718;
		upArea->m_skillId = 4;
		upArea->m_aimXCm = 10;
		upArea->m_aimYCm = -20;
		// opcode, 종류 3, 공통 필드, 시전자 ID, SkillId, 조준점
		const auto upDecodedArea = RoundTripSpawn(std::move(upArea), std::array<unsigned char, 48>{7, 0, 3, 8, 7, 6, 5, 4, 3, 2, 1,
			0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0,
			0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 4, 0, 0, 0, 10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff});
		if (upDecodedArea == nullptr || upDecodedArea->m_objectType != GameData::EObjectType::AreaEffect)
		{
			return false;
		}
		const auto &area = static_cast<const Game::SAreaEffectObjectData &>(*upDecodedArea);
		if (area.m_netEntityId != 0x0102030405060708 || area.m_xCm != 1000 || area.m_yCm != -2000 || area.m_isMoving ||
			area.m_casterId != 0x1112131415161718 || area.m_skillId != 4 || area.m_aimXCm != 10 || area.m_aimYCm != -20)
		{
			return false;
		}

		auto upProjectile = std::make_unique<Game::SProjectileObjectData>();
		upProjectile->m_netEntityId = 0x0102030405060708;
		upProjectile->m_xCm = 1000;
		upProjectile->m_yCm = -2000;
		upProjectile->m_isMoving = true;
		upProjectile->m_destXCm = 10;
		upProjectile->m_destYCm = -20;
		upProjectile->m_casterId = 0x1112131415161718;
		upProjectile->m_skillId = 6;
		// opcode, 종류 4, 공통 필드(이동 중, 목적지), 시전자 ID, SkillId
		const auto upDecodedProjectile = RoundTripSpawn(std::move(upProjectile), std::array<unsigned char, 40>{7, 0, 4,
			8, 7, 6, 5, 4, 3, 2, 1, 0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff, 1, 10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff,
			0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11, 6, 0, 0, 0});
		if (upDecodedProjectile == nullptr || upDecodedProjectile->m_objectType != GameData::EObjectType::Projectile)
		{
			return false;
		}
		const auto &projectile = static_cast<const Game::SProjectileObjectData &>(*upDecodedProjectile);
		if (!projectile.m_isMoving || projectile.m_destXCm != 10 || projectile.m_destYCm != -20 ||
			projectile.m_casterId != 0x1112131415161718 || projectile.m_skillId != 6)
		{
			return false;
		}

		// 종류별 내용이 모자라면 핸들러를 부르지 않고 거절한다.
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << std::uint16_t{7} << std::uint8_t{4} << std::uint64_t{1} << std::int32_t{0} << std::int32_t{0} << std::uint8_t{0}
			<< std::int32_t{0} << std::int32_t{0} << std::uint64_t{2};
		CLoginHandler truncated;
		return spBuffer->IsValid() && !Game::DispatchClientPacket(*spBuffer, truncated) && truncated.m_spawnCalls == 0;
	}
}

namespace
{
	constexpr std::uint64_t kMoveNetEntityId = 0x0102030405060708;

	// 패킷을 opcode와 함께 직렬화하고 기대 바이트와 비교한다.
	template<typename TPacket, std::size_t N>
	[[nodiscard]]
	std::shared_ptr<CSerializableBuffer> SerializeAndCompare(const TPacket &packet, const std::array<unsigned char, N> &expected) noexcept
	{
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return nullptr;
		}
		*spBuffer << static_cast<std::uint16_t>(TPacket::kPacketType) << packet;
		if (!spBuffer->IsValid() || spBuffer->GetDataSize() != static_cast<int>(N) ||
			std::memcmp(spBuffer->GetContentBufferPtr(), expected.data(), N) != 0)
		{
			return nullptr;
		}
		return spBuffer;
	}

	// 클라이언트가 보내는 이동 요청을 서버 수신 View 경로로 읽는다.
	[[nodiscard]]
	bool CheckMoveRequests() noexcept
	{
		Game::SReqMoveStart start;
		start.m_destXCm = 1000;
		start.m_destYCm = -2000;
		start.m_clientXCm = 10;
		start.m_clientYCm = -20;
		const auto spStart = SerializeAndCompare(start, std::array<unsigned char, 18>{9, 0, 0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff,
			10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff});
		CSerializableBufferView startView;
		if (spStart == nullptr || !ServerNetworkLib::CSession::LoadView(startView, *spStart))
		{
			return false;
		}
		std::uint16_t opcode{};
		startView >> opcode;
		Game::SReqMoveStart decodedStart;
		if (opcode != 9 || !decodedStart.Deserialize(startView) || startView.GetDataSize() != 0 || decodedStart.m_destXCm != 1000 ||
			decodedStart.m_destYCm != -2000 || decodedStart.m_clientXCm != 10 || decodedStart.m_clientYCm != -20)
		{
			return false;
		}

		Game::SReqMoveStop stop;
		stop.m_clientXCm = 10;
		stop.m_clientYCm = -20;
		const auto spStop = SerializeAndCompare(stop, std::array<unsigned char, 10>{12, 0, 10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff});
		CSerializableBufferView stopView;
		if (spStop == nullptr || !ServerNetworkLib::CSession::LoadView(stopView, *spStop))
		{
			return false;
		}
		stopView >> opcode;
		Game::SReqMoveStop decodedStop;
		if (opcode != 12 || !decodedStop.Deserialize(stopView) || stopView.GetDataSize() != 0 || decodedStop.m_clientXCm != 10 ||
			decodedStop.m_clientYCm != -20)
		{
			return false;
		}

		Game::SReqRevive revive;
		revive.m_useItem = 1;
		const auto spRevive = SerializeAndCompare(revive, std::array<unsigned char, 3>{26, 0, 1});
		CSerializableBufferView reviveView;
		if (spRevive == nullptr || !ServerNetworkLib::CSession::LoadView(reviveView, *spRevive))
		{
			return false;
		}
		reviveView >> opcode;
		Game::SReqRevive decodedRevive;
		return opcode == 26 && decodedRevive.Deserialize(reviveView) && reviveView.GetDataSize() == 0 && decodedRevive.m_useItem == 1;
	}

	// 서버가 보내는 이동 응답과 통지를 클라이언트 디스패치로 읽는다.
	[[nodiscard]]
	bool CheckMoveResponses() noexcept
	{
		CLoginHandler handler;

		Game::SResMoveStart resStart;
		resStart.m_result = EResultCode::Rejected;
		const auto spResStart = SerializeAndCompare(resStart,
			std::array<unsigned char, 3>{10, 0, static_cast<unsigned char>(EResultCode::Rejected)});
		if (spResStart == nullptr || !Game::DispatchClientPacket(*spResStart, handler) || handler.m_resMoveStart.m_result != EResultCode::Rejected)
		{
			return false;
		}

		Game::SMoveStartData move;
		move.m_netEntityId = kMoveNetEntityId;
		move.m_startXCm = 125;
		move.m_startYCm = -250;
		move.m_destXCm = 1000;
		move.m_destYCm = -2000;
		Game::SNotiMoveStartList notiStart;
		notiStart.m_moves.push_back(move);
		const auto spNotiStart = SerializeAndCompare(notiStart, std::array<unsigned char, 28>{23, 0, 1, 0, 8, 7, 6, 5, 4, 3, 2, 1,
			125, 0, 0, 0, 0x06, 0xff, 0xff, 0xff, 0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff});
		if (spNotiStart == nullptr || !Game::DispatchClientPacket(*spNotiStart, handler) || handler.m_moveStartList.m_moves.size() != 1)
		{
			return false;
		}
		const auto &receivedMove = handler.m_moveStartList.m_moves.front();
		if (receivedMove.m_netEntityId != kMoveNetEntityId || receivedMove.m_startXCm != 125 || receivedMove.m_startYCm != -250 ||
			receivedMove.m_destXCm != 1000 || receivedMove.m_destYCm != -2000)
		{
			return false;
		}

		Game::SResMoveStop resStop;
		resStop.m_result = EResultCode::Success;
		const auto spResStop = SerializeAndCompare(resStop, std::array<unsigned char, 3>{13, 0, 0});
		if (spResStop == nullptr || !Game::DispatchClientPacket(*spResStop, handler) || handler.m_resMoveStop.m_result != EResultCode::Success)
		{
			return false;
		}

		Game::SNotiMoveStop notiStop;
		notiStop.m_netEntityId = kMoveNetEntityId;
		notiStop.m_xCm = 125;
		notiStop.m_yCm = -250;
		const auto spNotiStop = SerializeAndCompare(notiStop, std::array<unsigned char, 18>{14, 0, 8, 7, 6, 5, 4, 3, 2, 1,
			125, 0, 0, 0, 0x06, 0xff, 0xff, 0xff});
		if (spNotiStop == nullptr || !Game::DispatchClientPacket(*spNotiStop, handler) ||
			handler.m_notiMoveStop.m_netEntityId != kMoveNetEntityId || handler.m_notiMoveStop.m_xCm != 125 || handler.m_notiMoveStop.m_yCm != -250)
		{
			return false;
		}

		Game::SNotiMoveSync notiSync;
		notiSync.m_netEntityId = kMoveNetEntityId;
		notiSync.m_xCm = -375;
		notiSync.m_yCm = 500;
		const auto spNotiSync = SerializeAndCompare(notiSync, std::array<unsigned char, 18>{15, 0, 8, 7, 6, 5, 4, 3, 2, 1,
			0x89, 0xfe, 0xff, 0xff, 0xf4, 0x01, 0, 0});
		if (spNotiSync == nullptr || !Game::DispatchClientPacket(*spNotiSync, handler) ||
			handler.m_notiMoveSync.m_netEntityId != kMoveNetEntityId || handler.m_notiMoveSync.m_xCm != -375 || handler.m_notiMoveSync.m_yCm != 500 ||
			handler.m_moveCalls != 5)
		{
			return false;
		}

		Game::SNotiHpChange hpChange;
		hpChange.m_netEntityId = kMoveNetEntityId;
		hpChange.m_hp = 300;
		const auto spHpChange = SerializeAndCompare(hpChange, std::array<unsigned char, 14>{24, 0, 8, 7, 6, 5, 4, 3, 2, 1,
			0x2c, 0x01, 0, 0});
		if (spHpChange == nullptr || !Game::DispatchClientPacket(*spHpChange, handler) ||
			handler.m_notiHpChange.m_netEntityId != kMoveNetEntityId || handler.m_notiHpChange.m_hp != 300)
		{
			return false;
		}

		Game::SNotiMyCharacterStatus myStatus;
		myStatus.m_hp = 80;
		myStatus.m_maxHp = 300;
		const auto spMyStatus = SerializeAndCompare(myStatus, std::array<unsigned char, 10>{25, 0, 80, 0, 0, 0, 0x2c, 0x01, 0, 0});
		if (spMyStatus == nullptr || !Game::DispatchClientPacket(*spMyStatus, handler) ||
			handler.m_notiMyCharacterStatus.m_hp != 80 || handler.m_notiMyCharacterStatus.m_maxHp != 300)
		{
			return false;
		}

		Game::SResRevive resRevive;
		resRevive.m_result = EResultCode::Success;
		resRevive.m_mapId = 300;
		resRevive.m_instanceId = kMoveNetEntityId;
		resRevive.m_xCm = 5;
		resRevive.m_yCm = -2;
		const auto spResRevive = SerializeAndCompare(resRevive, std::array<unsigned char, 23>{27, 0,
			static_cast<unsigned char>(EResultCode::Success), 0x2c, 0x01, 0, 0, 8, 7, 6, 5, 4, 3, 2, 1,
			5, 0, 0, 0, 0xfe, 0xff, 0xff, 0xff});
		if (spResRevive == nullptr || !Game::DispatchClientPacket(*spResRevive, handler) || handler.m_resRevive.m_mapId != 300 ||
			handler.m_resRevive.m_instanceId != kMoveNetEntityId || handler.m_resRevive.m_xCm != 5 || handler.m_resRevive.m_yCm != -2)
		{
			return false;
		}

		// 필드가 모자라거나 결과 값이 정의되지 않았으면 핸들러를 부르지 않고 거절한다.
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr)
		{
			return false;
		}
		*spBuffer << std::uint16_t{23} << std::uint16_t{1} << kMoveNetEntityId << std::int32_t{0} << std::int32_t{0} << std::int32_t{0};
		CLoginHandler truncated;
		if (!spBuffer->IsValid() || Game::DispatchClientPacket(*spBuffer, truncated) || truncated.m_moveCalls != 0)
		{
			return false;
		}
		spBuffer->Clear();
		*spBuffer << std::uint16_t{10} << std::uint8_t{0xff};
		CLoginHandler undefined;
		return spBuffer->IsValid() && !Game::DispatchClientPacket(*spBuffer, undefined) && undefined.m_moveCalls == 0;
	}

	// 스킬 요청은 서버 수신 View 경로로, 응답과 통지는 클라이언트 디스패치로 읽는다.
	[[nodiscard]]
	bool CheckSkillPackets()
	{
		Game::SReqSkill request;
		request.m_requestId = 0x01020304;
		request.m_skillId = 3;
		request.m_targetId = kMoveNetEntityId;
		request.m_aimXCm = 1000;
		request.m_aimYCm = -2000;
		request.m_targetIds = {kMoveNetEntityId, 2};
		const auto spRequest = SerializeAndCompare(request, std::array<unsigned char, 44>{16, 0, 4, 3, 2, 1, 3, 0, 0, 0,
			8, 7, 6, 5, 4, 3, 2, 1,
			0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff, 2, 0, 8, 7, 6, 5, 4, 3, 2, 1, 2, 0, 0, 0, 0, 0, 0, 0});
		CSerializableBufferView requestView;
		if (spRequest == nullptr || !ServerNetworkLib::CSession::LoadView(requestView, *spRequest))
		{
			return false;
		}
		std::uint16_t opcode{};
		requestView >> opcode;
		Game::SReqSkill decoded;
		if (opcode != 16 || !decoded.Deserialize(requestView) || requestView.GetDataSize() != 0 ||
			decoded.m_requestId != 0x01020304 || decoded.m_skillId != 3 ||
			decoded.m_targetId != kMoveNetEntityId || decoded.m_aimXCm != 1000 || decoded.m_aimYCm != -2000 ||
			decoded.m_targetIds != request.m_targetIds)
		{
			return false;
		}

		// 대상 목록은 32개까지다. 하나라도 넘으면 보내지 않는다.
		request.m_targetIds.assign(32, 1);
		auto spBuffer = CSerializableBuffer::MakeShared();
		if (spBuffer == nullptr || !request.Serialize(*spBuffer))
		{
			return false;
		}
		request.m_targetIds.push_back(1);
		spBuffer->Clear();
		if (request.Serialize(*spBuffer))
		{
			return false;
		}

		CLoginHandler handler;
		Game::SResSkill response;
		response.m_result = EResultCode::Rejected;
		response.m_requestId = 0x01020304;
		response.m_skillId = 3;
		response.m_originXCm = 10;
		response.m_originYCm = -20;
		const auto spResponse = SerializeAndCompare(response, std::array<unsigned char, 19>{17, 0, 1, 4, 3, 2, 1, 3, 0, 0, 0,
			10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff});
		if (spResponse == nullptr || !Game::DispatchClientPacket(*spResponse, handler) ||
			handler.m_resSkill.m_result != EResultCode::Rejected || handler.m_resSkill.m_requestId != 0x01020304 ||
			handler.m_resSkill.m_skillId != 3 || handler.m_resSkill.m_originXCm != 10 || handler.m_resSkill.m_originYCm != -20)
		{
			return false;
		}

		Game::SNotiSkillCast cast;
		cast.m_casterId = kMoveNetEntityId;
		cast.m_skillId = 3;
		cast.m_originXCm = 10;
		cast.m_originYCm = -20;
		cast.m_aimXCm = 1000;
		cast.m_aimYCm = -2000;
		const auto spCast = SerializeAndCompare(cast, std::array<unsigned char, 30>{18, 0, 8, 7, 6, 5, 4, 3, 2, 1, 3, 0, 0, 0,
			10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff, 0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff});
		if (spCast == nullptr || !Game::DispatchClientPacket(*spCast, handler) || handler.m_notiSkillCast.m_casterId != kMoveNetEntityId ||
			handler.m_notiSkillCast.m_skillId != 3 || handler.m_notiSkillCast.m_originXCm != 10 || handler.m_notiSkillCast.m_originYCm != -20 ||
			handler.m_notiSkillCast.m_aimXCm != 1000 || handler.m_notiSkillCast.m_aimYCm != -2000)
		{
			return false;
		}

		// 발동 통지는 타입만 다르고 내용이 시전 시작과 같다.
		Game::SNotiSkill fired;
		fired.m_casterId = kMoveNetEntityId;
		fired.m_skillId = 3;
		fired.m_originXCm = 10;
		fired.m_originYCm = -20;
		fired.m_aimXCm = 1000;
		fired.m_aimYCm = -2000;
		const auto spFired = SerializeAndCompare(fired, std::array<unsigned char, 30>{19, 0, 8, 7, 6, 5, 4, 3, 2, 1, 3, 0, 0, 0,
			10, 0, 0, 0, 0xec, 0xff, 0xff, 0xff, 0xe8, 0x03, 0, 0, 0x30, 0xf8, 0xff, 0xff});
		if (spFired == nullptr || !Game::DispatchClientPacket(*spFired, handler) || handler.m_notiSkill.m_casterId != kMoveNetEntityId ||
			handler.m_notiSkill.m_skillId != 3 || handler.m_notiSkill.m_originXCm != 10 || handler.m_notiSkill.m_originYCm != -20 ||
			handler.m_notiSkill.m_aimXCm != 1000 || handler.m_notiSkill.m_aimYCm != -2000)
		{
			return false;
		}

		Game::SNotiSkillHit hit;
		hit.m_casterId = kMoveNetEntityId;
		hit.m_requestId = 0x01020304;
		hit.m_skillId = 3;
		Game::SSkillHit target;
		target.m_targetId = 2;
		target.m_damage = 150;
		target.m_hp = 0;
		hit.m_hits = {target};
		const auto spHit = SerializeAndCompare(hit, std::array<unsigned char, 36>{20, 0, 8, 7, 6, 5, 4, 3, 2, 1, 4, 3, 2, 1, 3, 0, 0, 0,
			1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0x96, 0, 0, 0, 0, 0, 0, 0});
		if (spHit == nullptr || !Game::DispatchClientPacket(*spHit, handler) || handler.m_notiSkillHit.m_casterId != kMoveNetEntityId ||
			handler.m_notiSkillHit.m_requestId != 0x01020304 || handler.m_notiSkillHit.m_skillId != 3 ||
			handler.m_notiSkillHit.m_hits.size() != 1 ||
			handler.m_notiSkillHit.m_hits[0].m_targetId != 2 || handler.m_notiSkillHit.m_hits[0].m_damage != 150 ||
			handler.m_notiSkillHit.m_hits[0].m_hp != 0 || handler.m_skillCalls != 4)
		{
			return false;
		}

		// 개수가 본문보다 많거나 32를 넘으면 핸들러를 부르지 않고 거절한다.
		CLoginHandler rejected;
		spBuffer->Clear();
		*spBuffer << std::uint16_t{20} << kMoveNetEntityId << std::uint32_t{1} << std::uint32_t{3} << std::uint16_t{2}
			<< std::uint64_t{2} << std::uint32_t{150} << std::uint32_t{0};
		if (!spBuffer->IsValid() || Game::DispatchClientPacket(*spBuffer, rejected))
		{
			return false;
		}
		spBuffer->Clear();
		*spBuffer << std::uint16_t{20} << kMoveNetEntityId << std::uint32_t{1} << std::uint32_t{3} << std::uint16_t{33};
		for (int index = 0; index < 33; ++index)
		{
			*spBuffer << std::uint64_t{2} << std::uint32_t{150} << std::uint32_t{0};
		}
		return spBuffer->IsValid() && !Game::DispatchClientPacket(*spBuffer, rejected) && rejected.m_skillCalls == 0;
	}
}

int main(void)
{
	return CheckRequest() && CheckResponse(EResultCode::Success, ToCharacterData(SDbCharacter{1001, 91, 12})) &&
		CheckResponse(EResultCode::Success, ToCharacterData(SDbCharacter{1002, 92, std::nullopt})) &&
		CheckResponse(EResultCode::Rejected, Game::SCharacterData{}) &&
		CheckResponse(EResultCode::InvalidLoginId, Game::SCharacterData{}) &&
		CheckResponse(EResultCode::DuplicateLogin, Game::SCharacterData{}) && CheckUndefinedResult() && CheckWorldMoveResponse() &&
		CheckSpawn() && CheckMonsterSpawn() && CheckFullLists() && CheckSkillEffectSpawns() && CheckMoveRequests() &&
		CheckMoveResponses() && CheckSkillPackets() ? 0 : 1;
}
