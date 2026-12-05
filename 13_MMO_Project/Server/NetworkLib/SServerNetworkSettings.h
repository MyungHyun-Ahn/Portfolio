#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace ServerNetworkLib
{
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

		// Server 섹션을 검증한다. 파일에 없는 프로토콜·내부 값은 변경하지 않는다.
		// - 성공: outSettings에 값을 쓰고 outError는 nullptr이다.
		// - 실패: outSettings는 바꾸지 않고 outError는 정적 문자열을 가리킨다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SServerNetworkSettings &outSettings, const wchar_t *&outError);
	};
}
