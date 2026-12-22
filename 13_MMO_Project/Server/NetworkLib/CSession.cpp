#include "ServerNetworkLibPch.h"
#include "SNetworkCounters.h"

namespace ServerNetworkLib
{
	// Mailbox는 세션 수신 큐에 넣고, Direct는 OnRecv에 넘긴 뒤 해제한다.
	bool CSession::deliverPacket(CSerializableBufferView *pView) noexcept
	{
		if (g_pServer->GetRecvMode() == ERecvMode::Mailbox)
		{
			m_recvMsgQueue.Enqueue(pView);
			return true;
		}

		const bool isHandled = g_pServer->OnRecv(m_sessionId, *pView);
		CSerializableBufferView::Free(pView);
		return isHandled;
	}

	bool CSession::dequeueSendBuffer(CSerializableBuffer *&pOutMessage) noexcept
	{
		if (g_pServer->GetRecvMode() == ERecvMode::Mailbox)
		{
			return m_spscSendBufferQueue.TryDequeue(pOutMessage);
		}

		if (g_pServer->GetRecvMode() == ERecvMode::Direct)
		{
			// 빈 큐에 Dequeue하면 개수가 잠깐 -1이 되어 넣는 쪽이 잘못 읽는다. 꺼내는 쪽이 하나라 개수를 먼저 봐도 된다.
			return m_lfSendBufferQueue.GetUseSize() > 0 && m_lfSendBufferQueue.Dequeue(&pOutMessage);
		}

		return false;
	}

	bool CSession::isSendQueueEmpty() const noexcept
	{
		if (g_pServer->GetRecvMode() == ERecvMode::Mailbox)
		{
			return m_spscSendBufferQueue.IsEmpty();
		}

		if (g_pServer->GetRecvMode() == ERecvMode::Direct)
		{
			return m_lfSendBufferQueue.GetUseSize() <= 0;
		}

		return true;
	}

	// 분할 패킷을 이어 붙이고 완성된 패킷을 검증해서 수신 방식대로 넘긴다.
	bool CSession::RecvCompleted(int size) noexcept
	{
		constexpr int kRecvHeaderBytes = sizeof(SPacketHeader);
		const BYTE packetCode = g_pServer->GetPacketCode();
		const EPacketMode mode = g_pServer->GetPacketMode();
		if (size <= 0 || size > m_pRecvBuffer->GetCapacity())
		{
			if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
				CRecvBuffer::Free(m_pRecvBuffer);
			m_pRecvBuffer = nullptr;

			if (m_pDelayedBuffer != nullptr)
			{
				CSerializableBufferView::Free(m_pDelayedBuffer);
				m_pDelayedBuffer = nullptr;
			}
			return false;
		}

		m_pRecvBuffer->MoveRear(size);

		// 이전 수신에서 잘린 패킷부터 처리한다.
		if (m_pDelayedBuffer != nullptr)
		{
			auto *pView = m_pDelayedBuffer;
			SPacketHeader header;
			if (pView->isReadHeaderSize() < kRecvHeaderBytes)
			{
				// 헤더가 또 나뉠 수 있으니 이번에 받은 만큼만 이어 붙인다.
				const int headerBytes = (std::min)(kRecvHeaderBytes - pView->isReadHeaderSize(), m_pRecvBuffer->GetUseSize());
				pView->writeDelayedHeader(m_pRecvBuffer->GetFrontPtr(), headerBytes);
				m_pRecvBuffer->MoveFront(headerBytes);
				if (pView->isReadHeaderSize() < kRecvHeaderBytes)
				{
					if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
						CRecvBuffer::Free(m_pRecvBuffer);
					m_pRecvBuffer = nullptr;
					return true;
				}

				pView->getDelayedHeader(reinterpret_cast<char *>(&header), kRecvHeaderBytes);
				if (!IsValidPacketHeader(header, packetCode))
				{
					if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
						CRecvBuffer::Free(m_pRecvBuffer);
					m_pRecvBuffer = nullptr;

					if (m_pDelayedBuffer != nullptr)
					{
						CSerializableBufferView::Free(m_pDelayedBuffer);
						m_pDelayedBuffer = nullptr;
					}
					return false;
				}

				const int frameBytes = kRecvHeaderBytes + header.m_len;
				char *pBuffer = new (std::nothrow) char[frameBytes];
				if (pBuffer == nullptr)
				{
					if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
						CRecvBuffer::Free(m_pRecvBuffer);
					m_pRecvBuffer = nullptr;

					if (m_pDelayedBuffer != nullptr)
					{
						CSerializableBufferView::Free(m_pDelayedBuffer);
						m_pDelayedBuffer = nullptr;
					}
					return false;
				}
				pView->initStorage(pBuffer, frameBytes);
				pView->copy(reinterpret_cast<char *>(&header), kRecvHeaderBytes);
			}
			else
			{
				pView->getHeader(reinterpret_cast<char *>(&header), kRecvHeaderBytes);
			}

			const int bodyBytes = (std::min)(header.m_len - pView->GetDataSize(), m_pRecvBuffer->GetUseSize());
			pView->copy(m_pRecvBuffer->GetFrontPtr(), bodyBytes);
			m_pRecvBuffer->MoveFront(bodyBytes);
			if (pView->GetDataSize() < header.m_len)
			{
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;
				return true;
			}

			if (!DecodePacket(pView->getBufferPtr(), pView->getFullSize(), mode))
			{
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;

				if (m_pDelayedBuffer != nullptr)
				{
					CSerializableBufferView::Free(m_pDelayedBuffer);
					m_pDelayedBuffer = nullptr;
				}
				return false;
			}

			m_pDelayedBuffer = nullptr;
			InterlockedIncrement(&g_networkCounters.m_recvTps);
			if (!deliverPacket(pView))
			{
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;
				return false;
			}
		}

		for (int useSize = m_pRecvBuffer->GetUseSize(); useSize > 0; useSize = m_pRecvBuffer->GetUseSize())
		{
			if (useSize < kRecvHeaderBytes)
			{
				m_pDelayedBuffer = CSerializableBufferView::alloc();
				m_pDelayedBuffer->writeDelayedHeader(m_pRecvBuffer->GetFrontPtr(), useSize);
				m_pRecvBuffer->MoveFront(useSize);
				break;
			}

			SPacketHeader header;
			m_pRecvBuffer->Peek(reinterpret_cast<char *>(&header), kRecvHeaderBytes);
			if (!IsValidPacketHeader(header, packetCode))
			{
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;

				if (m_pDelayedBuffer != nullptr)
				{
					CSerializableBufferView::Free(m_pDelayedBuffer);
					m_pDelayedBuffer = nullptr;
				}
				return false;
			}

			const int frameBytes = kRecvHeaderBytes + header.m_len;
			auto *pView = CSerializableBufferView::alloc();
			if (useSize < frameBytes)
			{
				m_pDelayedBuffer = pView;
				char *pBuffer = new (std::nothrow) char[frameBytes];
				if (pBuffer == nullptr)
				{
					if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
						CRecvBuffer::Free(m_pRecvBuffer);
					m_pRecvBuffer = nullptr;

					if (m_pDelayedBuffer != nullptr)
					{
						CSerializableBufferView::Free(m_pDelayedBuffer);
						m_pDelayedBuffer = nullptr;
					}
					return false;
				}
				pView->initStorage(pBuffer, frameBytes);
				pView->copy(m_pRecvBuffer->GetFrontPtr(), useSize);
				m_pRecvBuffer->MoveFront(useSize);
				break;
			}

			// 한 페이지에서 끝난 패킷은 오프셋으로만 참조한다.
			const int offsetStart = m_pRecvBuffer->GetFrontOffset();
			pView->init(MHLib::utils::CSmartPtr<CRecvBuffer>(m_pRecvBuffer), offsetStart, offsetStart + frameBytes);
			m_pRecvBuffer->MoveFront(frameBytes);
			if (!DecodePacket(pView->getBufferPtr(), pView->getFullSize(), mode))
			{
				CSerializableBufferView::Free(pView);
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;

				if (m_pDelayedBuffer != nullptr)
				{
					CSerializableBufferView::Free(m_pDelayedBuffer);
					m_pDelayedBuffer = nullptr;
				}
				return false;
			}

			InterlockedIncrement(&g_networkCounters.m_recvTps);
			if (!deliverPacket(pView))
			{
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;
				return false;
			}
		}
		if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
			CRecvBuffer::Free(m_pRecvBuffer);
		m_pRecvBuffer = nullptr;
		return true;
	}

	// m_iSendCount를 믿고 할당 해제를 진행
	// * 논블락킹 I/O일 때만 Send를 요청한 데이터보다 덜 보내는 상황이 발생 가능
	// * 비동기 I/O는 무조건 전부 보내고 완료 통지가 도착함

	void CSession::SendCompleted(int size) noexcept
	{
		InterlockedAdd(&g_networkCounters.m_sendTps, m_sendCount);

		for (int count = 0; count < m_sendCount; count++)
		{
			if (m_pSendBuffers[count]->DecreaseRef() == 0)
			{
				CSerializableBuffer::Free(m_pSendBuffers[count]);
			}
		}

		m_sendCount = 0;

		InterlockedExchange(&m_sendFlag, FALSE);

		PostSend();
	}

	bool CSession::PostRecv() noexcept
	{
		int errVal;
		int retVal;

		// 여기서는 수동 Ref 버전이 필요
		// * WSARecv에서 Ref 관리가 불가능

		InterlockedIncrement(&m_ioCountAndRelease);
		if ((m_ioCountAndRelease & CSession::sm_releaseFlag) == CSession::sm_releaseFlag)
		{
			InterlockedDecrement(&m_ioCountAndRelease);
			return FALSE;
		}

		// 완료 통지가 올 때까지 수신 페이지 참조를 유지한다.
		m_pRecvBuffer = CRecvBuffer::Alloc();
		m_pRecvBuffer->IncreaseRef();
		WSABUF wsaBuf{ static_cast<ULONG>(m_pRecvBuffer->GetCapacity()), m_pRecvBuffer->GetPQueuePtr() };

		ZeroMemory((m_pMyOverlappedStartAddr + 1), sizeof(OVERLAPPED));

		DWORD flag = 0;
		{
			retVal = WSARecv(m_sessionSocket, &wsaBuf, 1, nullptr, &flag, (LPWSAOVERLAPPED)(m_pMyOverlappedStartAddr + 1), NULL);
		}
		if (retVal == SOCKET_ERROR)
		{
			errVal = WSAGetLastError();
			if (errVal != WSA_IO_PENDING)
			{
				if (errVal != WSAECONNABORTED && errVal != WSAECONNRESET && errVal != WSAEINTR)
					g_pLogger->WriteLog(ELogLevel::Error, L"NetworkLib", m_sessionId, std::source_location::current(),
						L"event=recv_failed error_code=%d | 소켓 수신 요청에 실패했습니다.", errVal);
				if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
					CRecvBuffer::Free(m_pRecvBuffer);
				m_pRecvBuffer = nullptr;

				if (m_pDelayedBuffer != nullptr)
				{
					CSerializableBufferView::Free(m_pDelayedBuffer);
					m_pDelayedBuffer = nullptr;
				}

				// 사실 여기선 0이 될 일이 없음
				// 반환값을 사용안해도 됨
				if (InterlockedDecrement(&m_ioCountAndRelease) == 0)
				{
					return FALSE;
				}
			}
			else
			{
				if (m_cancelIoCalled)
				{
					CancelIoEx((HANDLE)m_sessionSocket, nullptr);
					return FALSE;
				}
			}
		}

		return TRUE;
	}

	bool CSession::PostSend(bool isSendFlag) noexcept
	{
		int errVal;
		int retVal;

		if (!isSendFlag)
		{
			if (isSendQueueEmpty())
			{
				return FALSE;
			}

			// enqueue 비트는 건드리지 않고 플래그만 잡는다. 여기서 지우면 플래그를 놓으려는 스레드가 새 패킷을 모르고 나간다.
			if ((InterlockedOr(&m_sendFlag, TRUE) & TRUE) == TRUE)
			{
				return FALSE;
			}
		}

		// enqueue 비트는 플래그를 잡은 스레드가 큐를 확인하기 전에 지운다. 이 뒤에 들어온 패킷은 비트를 다시 켜므로 아래 CAS가 실패한다.
		InterlockedAnd(&m_sendFlag, TRUE);
		if (isSendQueueEmpty())
		{
			LONG beforeSendFlag = InterlockedCompareExchange(&m_sendFlag, FALSE, TRUE);
			if ((beforeSendFlag & sm_enqueueFlag) == sm_enqueueFlag) // 최상위 비트 켜졌으면
			{
				PostSend(TRUE);
				return FALSE;
			}
			return FALSE;
		}

		InterlockedIncrement(&m_ioCountAndRelease);
		if ((m_ioCountAndRelease & CSession::sm_releaseFlag) == CSession::sm_releaseFlag)
		{
			InterlockedDecrement(&m_ioCountAndRelease);
			InterlockedExchange(&m_sendFlag, FALSE);
			return FALSE;
		}

		WSABUF wsaBuf[kWsasendMaxBufferCount];

		// 비어 있지 않음을 확인했으므로 하나 이상 꺼낸다.
		int count;
		for (count = 0; count < kWsasendMaxBufferCount; count++)
		{
			CSerializableBuffer *pSBuffer;
			if (!dequeueSendBuffer(pSBuffer))
			{
				break;
			}

			wsaBuf[count].buf = pSBuffer->GetBufferPtr();
			wsaBuf[count].len = pSBuffer->GetFullSize();

			m_pSendBuffers[count] = pSBuffer;
		}
		m_sendCount = count;

		// WSASEND_MAX_BUFFER_COUNT 만큼 1초에 몇번 보내는지 카운트
		// 이 수치가 높다면 더 늘릴 것
		if (m_sendCount == kWsasendMaxBufferCount)
			InterlockedIncrement(&g_networkCounters.m_maxSendCount);

		InterlockedAnd(&m_sendFlag, TRUE);

		ZeroMemory((m_pMyOverlappedStartAddr + 2), sizeof(OVERLAPPED));
		InterlockedIncrement64(&g_networkCounters.m_sendCallCount);
		{
			// 프로파일러를 쓰지 않는 서버(g_pProfiler가 없음)에서는 기록하지 않는다.
			PROFILE_SCOPE("Net.WSASend");
			retVal = WSASend(m_sessionSocket, wsaBuf, m_sendCount, nullptr, 0, (LPOVERLAPPED)(m_pMyOverlappedStartAddr + 2), NULL);
		}
		if (retVal == SOCKET_ERROR)
		{
			errVal = WSAGetLastError();
			if (errVal != WSA_IO_PENDING)
			{
				if (errVal != WSAECONNABORTED && errVal != WSAECONNRESET && errVal != WSAEINTR)
					g_pLogger->WriteLog(ELogLevel::Error, L"NetworkLib", m_sessionId, std::source_location::current(),
						L"event=send_failed error_code=%d | 소켓 송신 요청에 실패했습니다.", errVal);

				// 사실 여기선 0이 될 일이 없음
				// 반환값을 사용안해도 됨
				if (InterlockedDecrement(&m_ioCountAndRelease) == 0)
				{
					return FALSE;
				}
			}
			else
			{
				InterlockedIncrement64(&g_networkCounters.m_sendPendingCount);
				if (m_cancelIoCalled)
				{
					CancelIoEx((HANDLE)m_sessionSocket, nullptr);
					return FALSE;
				}
			}
		}

		return TRUE;
	}

	void CSession::Clear() noexcept
	{
		for (int count = 0; count < m_sendCount; count++)
		{
			if (m_pSendBuffers[count]->DecreaseRef() == 0)
			{
				CSerializableBuffer::Free(m_pSendBuffers[count]);
			}
		}

		m_sendCount = 0;

		// I/O 참조가 0일 때만 불려 PostSend와 겹치지 않는다. 이때는 이 함수가 송신 큐의 소비자다.
		CSerializableBuffer *pSendBuffer;
		while (dequeueSendBuffer(pSendBuffer))
		{
			// RefCount를 낮추고 0이라면 보낸 거 삭제
			if (pSendBuffer->DecreaseRef() == 0)
			{
				CSerializableBuffer::Free(pSendBuffer);
			}
		}

		LONG useBufferSize = m_recvMsgQueue.GetUseSize();
		for (int i = 0; i < useBufferSize; i++)
		{
			CSerializableBufferView *pBuffer;
			if (!m_recvMsgQueue.Dequeue(&pBuffer))
			{
				CCrashDump::Crash();
			}

			CSerializableBufferView::Free(pBuffer);
		}

		m_sessionSocket = INVALID_SOCKET;
		m_sessionId = 0;
		if (m_pRecvBuffer != nullptr && m_pRecvBuffer->DecreaseRef() == 0)
			CRecvBuffer::Free(m_pRecvBuffer);
		m_pRecvBuffer = nullptr;

		if (m_pDelayedBuffer != nullptr)
		{
			CSerializableBufferView::Free(m_pDelayedBuffer);
			m_pDelayedBuffer = nullptr;
		}
		InterlockedExchange(&m_sendFlag, FALSE);
	}
}
