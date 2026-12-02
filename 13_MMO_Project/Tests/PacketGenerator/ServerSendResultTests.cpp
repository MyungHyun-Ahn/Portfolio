#include "pch.h"
#include <WinSock2.h>
#include <MSWSock.h>
#include <Windows.h>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "MHLib/containers/LfDefine.h"
#include "MHLib/memory/CLfMemoryPool.h"
#include "MHLib/memory/CTlsMemoryPool.h"
#include "MHLib/memory/CTlsPagePool.h"
#include "MHLib/containers/CLfStack.h"
#include "MHLib/utils/CSmartPtr.h"
#include "PacketHeaders.h"
#include "NetworkLimits.h"
#include "CSerializableBuffer.h"
#include "CRecvBuffer.h"
#include "CSerializableBufferView.h"

namespace ServerNetworkLib
{
	using MHLib::containers::CLfStack;
	using NetworkCommonLib::CSerializableBuffer;
	using NetworkCommonLib::CSerializableBufferView;
	using NetworkCommonLib::EPacketMode;
	using NetworkCommonLib::kSessionIdMask;
	using NetworkCommonLib::kSessionIndexMask;
}

#include "CServer.h"
#include "MHLib/serialization/ISerializable.h"
#include "IncludePacketAll.g.h"
#include "ServerPacketSend.g.h"

namespace
{
	class CSendProbe final : public ServerNetworkLib::CServer
	{
	public:
		bool m_shouldAccept = false;
		int m_calls = 0;
		UINT64 m_sessionId = 0;

	private:
		bool OnConnectionRequest(const WCHAR *, USHORT) noexcept override
		{
			return false;
		}
		void OnAccept(UINT64) noexcept override
		{
		}
		void OnClientLeave(UINT64) noexcept override
		{
		}
		void OnError(int, WCHAR *) noexcept override
		{
		}
		void OnServerReady(USHORT) noexcept override
		{
		}
	};
}

// 이 픽스처는 NetworkLib를 링크하지 않고 생성 송신의 호출 대상과 반환값을 확인한다.
bool ServerNetworkLib::CServer::SendPacket(UINT64 sessionId, NetworkCommonLib::CSerializableBuffer *pPacket) noexcept
{
	auto &probe = static_cast<CSendProbe &>(*this);
	++probe.m_calls;
	probe.m_sessionId = sessionId;
	return pPacket != nullptr && probe.m_shouldAccept;
}

int main(void)
{
	constexpr UINT64 kSessionId = 0x123456789ABCDEF0ULL;
	CSendProbe server;
	Game::CServerPacketSender sender(server);
	const Game::SCharacterData characterData{};
	if (sender.SendResLogin(kSessionId, GameData::EResultCode::Rejected, characterData) ||
		server.m_calls != 1 || server.m_sessionId != kSessionId)
	{
		return 1;
	}
	server.m_shouldAccept = true;
	if (!sender.SendResLogin(kSessionId, GameData::EResultCode::Rejected, characterData) || server.m_calls != 2)
	{
		return 2;
	}
	constexpr std::uint8_t kUndefinedResult = 0xff;
	if (sender.SendResLogin(kSessionId, static_cast<GameData::EResultCode>(kUndefinedResult), characterData) || server.m_calls != 2)
	{
		return 3;
	}
	return 0;
}