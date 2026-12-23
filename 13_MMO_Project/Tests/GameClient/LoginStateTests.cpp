#include "pch.h"
#include "LoginId.h"

// 소켓이나 UE 없이 실제 응답 정책에 생성 DTO를 전달한다.
#include "ObservedObjectsTests.h"

int main(void)
{
	if (!TestObservedObjects()) return 80;
	if (!TestObservedLongFrameTurn()) return 81;
	if (!TestObservedMonster()) return 82;
	if (!TestObservedMoveVia()) return 83;
	using GameClientLib::CLoginState;
	using State = CLoginState::EState;
	// 서버의 결과 바이트를 직접 넣어 송신 코덱과 같은 오류를 공유하지 않게 한다.
	for (const std::uint8_t code : { 1, 2, 3, 255 })
	{
		auto wire = NetworkCommonLib::CSerializableBuffer::MakeShared();
		if (!wire) return 10;
		*wire << code << std::uint64_t{0} << std::uint32_t{0};
		Game::SResLogin decoded{};
		const bool valid = decoded.Deserialize(*wire);
		if (code == 255) { if (valid) return 11; continue; }
		if (!valid || static_cast<std::uint8_t>(decoded.m_result) != code) return 12;
		CLoginState attempt;
		attempt.OnSubmitted();
		if (!attempt.Apply(decoded) || attempt.GetState() != State::Rejected || !attempt.CanRequest()) return 13;
	}
	for (const wchar_t* pValid : {L"00123", L"BOT_00001", L"12a", L"_", L"abcdefghijABCDEFGHIJ"})
	{
		if (!GameClientLib::IsValidLoginId(pValid)) return 1;
	}
	for (const wchar_t* pInvalid : {L"", L"12-3", L"BOT 1", L"\xFF22OT", L"\x00E91", L"abcdefghijABCDEFGHIJK"})
	{
		if (GameClientLib::IsValidLoginId(pInvalid)) return 1;
	}
	CLoginState login;
	Game::SResLogin packet{};
	packet.m_result = GameData::EResultCode::Success;
	packet.m_characterData.m_characterId = 23;
	if (login.Apply(packet)) return 2;
	login.OnSubmitted();
	if (login.CanRequest() || login.GetState() != State::Waiting) return 3;
	packet.m_result = GameData::EResultCode::Rejected;
	if (login.Apply(packet)) return 4;
	packet.m_characterData.m_characterId = 0;
	if (!login.Apply(packet) || !login.CanRequest() || login.GetState() != State::Rejected) return 5;
	login.OnSubmitted();
	packet.m_result = GameData::EResultCode::Success;
	if (login.Apply(packet)) return 6;
	packet.m_characterData.m_characterId = 23;
	if (login.Apply(packet) || login.GetState() != State::Waiting) return 14;
	packet.m_characterData.m_lastLogoutMap = 7;
	if (!login.Apply(packet) || login.GetState() != State::Accepted || login.CanRequest()) return 7;
	packet.m_characterData.m_characterId = 99;
	if (login.Apply(packet) || login.GetData().m_characterId != 23 || login.GetData().m_lastLogoutMap != 7) return 8;
	GameClientLib::CWorldEntryState world;
	Game::SResWorldMove move{};
	move.m_result = GameData::EResultCode::Success;
	move.m_mapId = 7;
	move.m_instanceId = 9000000001ULL;
	if (world.Apply(move)) return 15;
	world.OnSubmitted(7);
	if (!world.Apply(move) || world.GetState() != GameClientLib::CWorldEntryState::EState::Loading ||
		world.GetMapId() != 7 || world.GetInstanceId() != move.m_instanceId) return 16;
	if (world.Apply(move)) return 17;
	Game::SResWorldMoveCompletion reply{};
	reply.m_netEntityId = 55;
	if (world.ApplyCompletion(reply)) return 20;
	world.OnCompletionSubmitted();
	reply.m_netEntityId = 0;
	if (world.ApplyCompletion(reply)) return 21;
	reply.m_netEntityId = 0xf123456789abcdefULL;
	reply.m_spawnXCm = -121;
	reply.m_spawnYCm = 212;
	if (!world.ApplyCompletion(reply) || !world.ApplyCompletion(reply) ||
		world.GetMapId() != 7 || world.GetInstanceId() != move.m_instanceId) return 22;
	world = {};
	world.OnSubmitted(5);
	if (world.Apply(move)) return 18;
	move.m_result = GameData::EResultCode::Rejected;
	move.m_mapId = 0;
	move.m_instanceId = 0;
	if (!world.Apply(move) || world.GetState() != GameClientLib::CWorldEntryState::EState::Rejected || world.GetMapId() ||
		world.GetInstanceId()) return 19;
	login = {};
	return login.GetData().m_characterId == 0 && !login.Apply(packet) ? 0 : 9;
}
