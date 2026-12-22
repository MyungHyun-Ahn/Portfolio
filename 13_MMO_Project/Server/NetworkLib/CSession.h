#pragma once

namespace ServerNetworkLib
{
	class CSession
	{
	public:
		friend class CServer;

		CSession() noexcept
			: m_sessionSocket(INVALID_SOCKET)
			, m_sessionId(0)
			, m_spscSendBufferQueue(g_pServer->GetRecvMode() == ERecvMode::Mailbox ? sm_maxPendingSendCount : 1)
		{
			// + 0 : AcceptEx
			// + 1 : Recv
			// + 2 : Send
			m_pMyOverlappedStartAddr = g_overlappedAllocator.Alloc();
		}

		~CSession() noexcept
		{
			if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
				CRecvBuffer::Free(m_pRecvBuffer);
			m_pRecvBuffer = nullptr;

			if (m_pDelayedBuffer != nullptr)
			{
				CSerializableBufferView::Free(m_pDelayedBuffer);
				m_pDelayedBuffer = nullptr;
			}
		}

		void Init(UINT64 sessionId) noexcept
		{
			m_sessionId = sessionId;
			InterlockedExchange(&m_sendFlag, FALSE);
			InterlockedExchange(&m_cancelIoCalled, FALSE);
			InterlockedExchange(&m_sendRequested, FALSE);
			InterlockedAnd(&m_ioCountAndRelease, ~sm_releaseFlag);
		}

		void Init(SOCKET socket, UINT64 sessionId) noexcept
		{
			m_sessionSocket = socket;
			m_sessionId = sessionId;
			InterlockedExchange(&m_sendFlag, FALSE);
			InterlockedExchange(&m_cancelIoCalled, FALSE);
			InterlockedExchange(&m_sendRequested, FALSE);
			InterlockedAnd(&m_ioCountAndRelease, ~sm_releaseFlag);
		}

		void Clear() noexcept;

		[[nodiscard]]
		bool RecvCompleted(int size) noexcept;

		// 인큐할 때 직렬화 버퍼의 포인터를 인큐


		// 큐 상한(sm_maxPendingSendCount)은 설정값이고, 넘으면 FALSE다. WSASend 한 번에는 kWsasendMaxBufferCount개씩 나눠 보낸다.
		inline bool SendPacket(CSerializableBuffer *pMessage) noexcept
		{
			if (!enqueueSendBuffer(pMessage))
				return FALSE;

			InterlockedOr(&m_sendFlag, sm_enqueueFlag);
			return TRUE;
		}

		void SendCompleted(int size) noexcept;

		bool PostRecv() noexcept;
		bool PostSend(bool isSendFlag = FALSE) noexcept;

	public:
		inline static CSession *Alloc() noexcept
		{
			CSession *pSession = sm_sessionPool.Alloc();
			return pSession;
		}

		inline static void Free(CSession *pDelSession) noexcept
		{
			pDelSession->Clear();
			sm_sessionPool.Free(pDelSession);
		}

		inline static LONG GetPoolCapacity() noexcept
		{
			return sm_sessionPool.GetCapacity();
		}
		inline static LONG GetPoolUsage() noexcept
		{
			return sm_sessionPool.GetUseCount();
		}

	private:
		// 완성된 패킷을 수신 방식대로 넘긴다. false면 세션을 끊어야 한다.
		[[nodiscard]]
		bool deliverPacket(CSerializableBufferView *pView) noexcept;

		// 송신 큐는 수신 방식에 따라 둘 중 하나만 쓴다. 아래 세 함수만 둘을 구분한다.
		// - Mailbox: 넣는 쪽이 세션을 소유한 콘텐츠 하나라 SPSC 큐를 쓴다. 가득 차면 넣지 않는다.
		// - Direct: IOCP 워커, DB 콜백 등 여러 스레드가 넣을 수 있어 CLfQueue를 쓴다. 넣은 뒤 상한을 확인한다.
		// - 꺼내는 쪽은 두 방식 모두 m_sendFlag를 잡은 PostSend 하나다(Clear는 I/O 참조가 0일 때만 돈다).
		[[nodiscard]]
		inline bool enqueueSendBuffer(CSerializableBuffer *pMessage) noexcept
		{
			// 넣자마자 PostSend가 보내고 참조를 내릴 수 있으므로 두 방식 모두 넣기 전에 참조를 올린다.
			if (g_pServer->GetRecvMode() == ERecvMode::Mailbox)
			{
				pMessage->IncreaseRef();
				if (m_spscSendBufferQueue.TryEnqueue(pMessage))
					return true;

				// 호출자가 참조를 하나 더 들고 있어 0이 되지 않는다.
				pMessage->DecreaseRef();
				return false;
			}

			if (g_pServer->GetRecvMode() == ERecvMode::Direct)
			{
				// 상한을 넘었어도 큐에 들어갔으므로 참조는 Clear가 내린다.
				pMessage->IncreaseRef();
				m_lfSendBufferQueue.Enqueue(pMessage);
				return m_lfSendBufferQueue.GetUseSize() <= sm_maxPendingSendCount;
			}

			return false;
		}

		[[nodiscard]]
		bool dequeueSendBuffer(CSerializableBuffer *&pOutMessage) noexcept;

		[[nodiscard]]
		bool isSendQueueEmpty() const noexcept;

	private:
		// 패딩 계산해서 세션 크기 최적화
		// + Interlock 사용하는 변수들은 캐시라인 띄워놓기
		// Release + IoCount
		LONG m_ioCountAndRelease = sm_releaseFlag;
		LONG m_sendCount = 0;
		CRecvBuffer *m_pRecvBuffer = nullptr;
		CSerializableBufferView *m_pDelayedBuffer = nullptr;
		SOCKET m_sessionSocket;
		UINT64 m_sessionId;
		WCHAR		m_clientAddrBuffer[16];
		// --- 64

		char	    m_acceptBuffer[64];
		// --- 128

		LONG		m_sendFlag = FALSE;
		USHORT		m_clientPort;
		char		m_dummy01[2]; // 패딩 계산용
		// Send 큐. Direct는 m_lfSendBufferQueue, Mailbox는 m_spscSendBufferQueue만 쓴다.
		MHLib::containers::CLfQueue<CSerializableBuffer *> 		m_lfSendBufferQueue;
		MHLib::containers::CLFSpscQueue<CSerializableBuffer *> 	m_spscSendBufferQueue;
		// m_pMyOverlappedStartAddr
		//  + 0 : ACCEPTEX
		//  + 1 : RECV
		//  + 2 : SEND
		OVERLAPPED *m_pMyOverlappedStartAddr = nullptr;
		CSerializableBuffer *m_pSendBuffers[kWsasendMaxBufferCount]; // 8 * 32 = 256

		LONG m_cancelIoCalled = FALSE;
		// 지연 송신 목록에 올라가 IOCP 워커의 송신 시작을 기다리는 중이면 TRUE다.
		LONG m_sendRequested = FALSE;

		// Recv 큐
		MHLib::containers::CLfQueue<CSerializableBufferView *> m_recvMsgQueue;
		// LONG m_ContentStatus = FALSE;

		// 총 460바이트

		inline static MHLib::memory::CTlsMemoryPoolManager<CSession, 16, 4> sm_sessionPool =
			MHLib::memory::CTlsMemoryPoolManager<CSession, 16, 4>();
		inline static LONG 	sm_releaseFlag = 0x80000000;
		inline static LONG 	sm_enqueueFlag = 0x80000000;
		// 세션 송신 큐 상한. CServer::Start가 첫 세션을 만들기 전에 MAX_PENDING_SEND_COUNT로 채운다.
		inline static INT 	sm_maxPendingSendCount = 0;
	};
}
