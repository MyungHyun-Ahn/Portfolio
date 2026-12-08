// 게임 서버와 게임 클라이언트(UE, 더미)가 같이 쓰는 프레이밍 값이다.
#pragma once

namespace Game
{
	// Net 모드 인코딩 키. CEncryption::sm_packetKey는 프로세스 전역이므로 네트워크를 시작하기 전에 한 번 설정한다.
	inline constexpr BYTE kPacketKey = 0x5d;
}
