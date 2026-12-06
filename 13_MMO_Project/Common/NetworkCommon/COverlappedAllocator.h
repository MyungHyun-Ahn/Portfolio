#pragma once

namespace NetworkCommonLib
{
// 오버랩 구조체를 최대한 페이지를 적게 사용하고 몰아넣기 위한 할당기
// - 할당 해제는 전혀 고려하지 않음

enum class EIoOperation
{
	AcceptEx,
	Recv,
	Send,
	// 세션 해제를 IOCP 워커에 넘기는 태그
	ReleaseSession = 5,
	// 지연 송신한 세션의 송신 시작을 IOCP 워커에 넘기는 태그
	SendRequest = 6,
	None = 400
};

inline constexpr unsigned long long operator ""_kb(unsigned long long val)
{
	return val * 1024;
}
inline constexpr unsigned long long operator ""_mb(unsigned long long val)
{
	return val * 1024 * 1024;
}

template<bool isPageLock>
class COverlappedAllocator
{
public:
	COverlappedAllocator() noexcept
	{
		int err;
		// 최소 최대 워킹셋 수정
		if constexpr (isPageLock)
		{
			SetProcessWorkingSetSize(GetCurrentProcess(), 1000_mb, (size_t)10000_mb);
		}

		m_pOverlappeds = (char *)VirtualAlloc(nullptr, 64_kb * kMaxBucketSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

		if constexpr (isPageLock)
		{
			if (VirtualLock(m_pOverlappeds, 64_kb * kMaxBucketSize) == FALSE)
			{
				err = GetLastError();
				__debugbreak();
			}
		}
	}

	OVERLAPPED *Alloc() noexcept
	{
		LONG index = InterlockedIncrement(&m_sessionIndex);
		OVERLAPPED *pRetOverlapped = (OVERLAPPED *)(m_pOverlappeds + (sizeof(OVERLAPPED) * 3 * index));
		return pRetOverlapped;
	}

	// (내 OVERLAPPED 시작주소 - VirtualAlloc 할당 시작 주소) / sizeof(OVERLAPPED) * 3 = 내 OverlappedInfo 배열 시작 인덱스
	inline int GetAcceptExIndex(ULONG_PTR myOverlappedPtr) const noexcept
	{
		int acceptExIndex = m_arrAcceptExIndex[(myOverlappedPtr - (ULONG_PTR)m_pOverlappeds) / (sizeof(OVERLAPPED) * 3)];
		return acceptExIndex;
	}

	inline void SetAcceptExIndex(ULONG_PTR myOverlappedPtr, int index) noexcept
	{
		m_arrAcceptExIndex[(myOverlappedPtr - (ULONG_PTR)m_pOverlappeds) / (sizeof(OVERLAPPED) * 3)] = index;
	}

	// (내 OVERLAPPED 시작주소 - VirtualAlloc 할당 시작 주소) % (sizeof(OVERLAPPED) * 3) / sizeof(OVERLAPPED)
	// - 0 : AcceptEx
	// - 1 : Recv
	// - 2 : Send
	inline EIoOperation CalOperation(ULONG_PTR myOverlappedPtr) const noexcept
	{
		EIoOperation oper = (EIoOperation)((myOverlappedPtr - (ULONG_PTR)m_pOverlappeds) % (sizeof(OVERLAPPED) * 3) / sizeof(OVERLAPPED));
		return oper;
	}

private:
	// 64KB를 1개의 버킷으로 간주
	// 처음 할당할 때 연결된 메모리 영역을 할당 받을 것임
	// MAX_BUCKET_SIZE * 64KB의 영역을 할당
	// 1개의 버킷은 최대 682개의 세션을 받을 수 있음
	// ex) 30개의 버킷을 할당하면 20480개의 세션을 받을 수 있음

	static constexpr int kMaxBucketSize = 30;
	LONG m_sessionIndex = -1;
	char *m_pOverlappeds = nullptr;
	LONG m_arrAcceptExIndex[(64_kb * kMaxBucketSize) / (sizeof(OVERLAPPED) * 3)];
};

extern COverlappedAllocator<false> g_overlappedAllocator;
}
