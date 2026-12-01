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

		// Server 섹션을 검증한다. 파일에 없는 프로토콜·내부 값은 변경하지 않는다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SServerNetworkSettings &outSettings, const wchar_t *&outError);
	};
}
