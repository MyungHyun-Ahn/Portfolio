#include "pch.h"
#include "GameLoginId.h"

// 소켓이나 UE 없이 실제 응답 정책에 생성 DTO를 전달한다.
int main(void)
{
	using Game::CLoginResponse;
	using State = CLoginResponse::EState;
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
		CLoginResponse attempt;
		attempt.OnSubmitted();
		if (!attempt.Apply(decoded) || attempt.GetState() != State::Rejected || !attempt.CanRequest()) return 13;
	}
	if (!Game::IsValidLoginId(L"00123") || Game::IsValidLoginId(L"12a")) return 1;
	CLoginResponse login;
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
	packet.m_characterData.m_lastLogoutMap = 7;
	if (!login.Apply(packet) || login.GetState() != State::Accepted || login.CanRequest()) return 7;
	packet.m_characterData.m_characterId = 99;
	if (login.Apply(packet) || login.GetData().m_characterId != 23 || login.GetData().m_lastLogoutMap != 7) return 8;
	login = {};
	return login.GetData().m_characterId == 0 && !login.Apply(packet) ? 0 : 9;
}
