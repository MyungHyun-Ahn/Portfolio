#include "ClientNetworkLibPch.h"
#include "SClientNetworkSettings.h"

namespace ClientNetworkLib
{
	bool SClientNetworkSettings::Load(MHLib::utils::CFileLoader &loader, SClientNetworkSettings &outSettings,
		const wchar_t *&outError)
	{
		constexpr const wchar_t *kSection = L"ClientNetwork";
		INT64 workerCount = 0;
		outError = L"ClientNetwork: WORKER_COUNT must be an integer (1..16)";
		if (!loader.Load(kSection, L"WORKER_COUNT", &workerCount) || workerCount < 1 || workerCount > 16)
			return false;

		constexpr int kMinRecvBufferBytes = static_cast<int>(NetworkCommonLib::CSerializableBuffer::EBufferDefine::PacketMaxSize);
		INT64 recvBufferBytes = 0;
		outError = L"ClientNetwork: RECV_BUFFER_BYTES must fit a full Net packet and the ring's cursor range";
		if (!loader.Load(kSection, L"RECV_BUFFER_BYTES", &recvBufferBytes)
			|| recvBufferBytes < kMinRecvBufferBytes || recvBufferBytes > NetworkCommonLib::kMaxRecvBufferBytes)
			return false;

		std::wstring mode;
		outError = kPacketModeError;
		if (!loader.Load(kSection, L"PACKET_MODE", &mode) || (mode != L"Net" && mode != L"Lan"))
			return false;

		INT64 maxQueuedPacketCount = 0;
		outError = L"ClientNetwork: MAX_QUEUED_PACKET_COUNT must be an integer (1..1000000)";
		if (!loader.Load(kSection, L"MAX_QUEUED_PACKET_COUNT", &maxQueuedPacketCount)
			|| maxQueuedPacketCount < 1 || maxQueuedPacketCount > 1000000)
			return false;

		outSettings.m_workerCount = static_cast<DWORD>(workerCount);
		outSettings.m_recvBufferBytes = static_cast<int>(recvBufferBytes);
		outSettings.m_maxQueuedPacketCount = static_cast<size_t>(maxQueuedPacketCount);
		outSettings.m_packetMode = mode == L"Lan" ? NetworkCommonLib::EPacketMode::Lan : NetworkCommonLib::EPacketMode::Net;
		outError = nullptr;
		return true;
	}
}