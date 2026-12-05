#pragma once

namespace MHLib::utils
{
	class CFileLoader;
}

namespace ClientNetworkLib
{
	struct SClientNetworkSettings
	{
		static constexpr wchar_t kPacketModeError[] = L"ClientNetwork: PACKET_MODE must be Net or Lan";

		DWORD m_workerCount = 1;
		int m_recvBufferBytes = 4096;
		NetworkCommonLib::EPacketMode m_packetMode = NetworkCommonLib::EPacketMode::Net;
		// 세션마다 앱이 아직 꺼내지 않은 수신 패킷 수 상한. 넘으면 끊는다.
		size_t m_maxQueuedPacketCount = 512;

		// ClientNetwork 섹션을 검증하고 성공했을 때만 설정을 채운다.
		[[nodiscard]]
		static bool Load(MHLib::utils::CFileLoader &loader, SClientNetworkSettings &outSettings, const wchar_t *&outError);
	};
}