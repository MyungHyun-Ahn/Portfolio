#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace ServerNetworkLib
{
	// 완성된 수신 패킷을 넘기는 방식. 서버 구현이 정하는 성질이라 설정 파일에서 읽지 않고, 파생 서버가 Start 전에 코드로 채운다.
	enum class ERecvMode
	{
		// 세션 수신 큐에 넣는다. 프레임 루프가 AcquireRecvSession으로 꺼내 처리한다(GameServer).
		Mailbox,
		// 수신을 완료한 IOCP 워커에서 바로 OnRecv를 부른다. 프레임 없이 요청마다 처리하는 서버용이다.
		Direct
	};

	struct SServerNetworkSettings
	{
		std::string m_ip;
		USHORT m_port;
		NetworkCommonLib::EPacketMode m_packetMode;
		INT m_maxSessionCount;
		INT m_acceptExCount;
		INT m_iocpWorkerCount;
		INT m_iocpConcurrency;
		BYTE m_packetCode;
		bool m_useZeroCopy = false;
		// 세션 송신 큐에 쌓일 수 있는 패킷 수. 넘으면 끊는다. WSASend 한 번에 담는 수(kWsasendMaxBufferCount)와 별개다.
		INT m_maxPendingSendCount = kWsasendMaxBufferCount;
		ERecvMode m_recvMode = ERecvMode::Mailbox;

		// Server 섹션을 검증한다. 파일에 없는 프로토콜·내부 값은 변경하지 않는다.
		// - 성공: outSettings에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outSettings는 바꾸지 않고 outError는 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SServerNetworkSettings &outSettings, const wchar_t *&outError);
	};
}
