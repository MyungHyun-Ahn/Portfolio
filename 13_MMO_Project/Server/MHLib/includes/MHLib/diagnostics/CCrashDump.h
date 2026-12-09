#pragma once

namespace MHLib::diagnostics
{
// 처리되지 않은 예외(SEH)와 CRT 오류(잘못된 인자, 순수 가상 호출, CRT 보고, abort)를 덤프로 남긴다.
// - 덤프는 실행 폴더에 하나만 남긴다. 전체 메모리 덤프라 모든 스레드의 스택이 함께 들어 있다.
// - 크래시 경로는 로거에 의존하지 않는다. 로거나 힙의 잠금을 잡은 채 크래시가 나도 덤프를 쓸 수 있게 하기 위해서다.
// - 스택 오버플로와 __fastfail(/GS 검사 실패 등)은 이 필터로 남기지 못한다. 필요하면 WER LocalDumps로 보완한다.
class CCrashDump
{
public:
	// main의 맨 앞에서 한 번 부른다. 로거보다 먼저 불러도 된다.
	static void Init()
	{
		_set_invalid_parameter_handler(MyInvalidParameterHandler);	// CRT 함수에 nullptr 전달
		_CrtSetReportMode(_CRT_WARN, 0);							// CRT 오류 메시지 표시 중단. 바로 덤프에 남기도록
		_CrtSetReportMode(_CRT_ASSERT, 0);							// CRT 오류 메시지 표시 중단. 바로 덤프에 남기도록
		_CrtSetReportMode(_CRT_ERROR, 0);							// CRT 오류 메시지 표시 중단. 바로 덤프에 남기도록

		_CrtSetReportHook(CustomReportHook);

		// pure virtual function called 에러 핸들러를 사용자 정의 함수로 우회
		_set_purecall_handler(MyPurecallHandler);

		// abort(처리되지 않은 C++ 예외의 terminate, 할당 실패 포함)도 덤프로 보낸다. CRT의 abort 메시지와 오류 보고는 끈다.
		_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
		signal(SIGABRT, MyAbortHandler);

		SetUnhandledExceptionFilter(MyExceptionFilter);
	}

	// debugbreak로 프로그램 크래시를 유발
	static void Crash()
	{
		__debugbreak();
	}

	// 실제 예외 발생시 덤프를 생성시키는 함수
	// - 처음 들어온 스레드만 덤프를 쓴다. 뒤에 들어온 스레드는 기다리고, 첫 스레드가 돌아가면 프로세스가 끝난다.
	//   (dbghelp는 여러 스레드가 동시에 부르면 안전하지 않다. 뒤의 스레드 스택도 덤프 안에 있다.)
	static LONG WINAPI MyExceptionFilter(__in PEXCEPTION_POINTERS pExceptionPointer)
	{
		if (InterlockedCompareExchange(&sm_isDumping, 1, 0) != 0)
		{
			Sleep(INFINITE);
		}

		// 같은 폴더에서 여러 프로세스가 같은 시각에 죽어도 덮어쓰지 않게 밀리초와 PID를 넣는다.
		SYSTEMTIME nowTime;
		GetLocalTime(&nowTime);
		WCHAR fileName[MAX_PATH];
		swprintf_s(fileName, L"Dump_%04u%02u%02u_%02u%02u%02u.%03u_PID%lu.dmp", nowTime.wYear, nowTime.wMonth, nowTime.wDay,
			nowTime.wHour, nowTime.wMinute, nowTime.wSecond, nowTime.wMilliseconds, GetCurrentProcessId());

		utils::CLogger::WriteEmergencyLogToStderr("event=crash | exception=0x%08lX thread=%lu dump=%ls\n",
			pExceptionPointer->ExceptionRecord->ExceptionCode, GetCurrentThreadId(), fileName);

		HANDLE hDumpFile = ::CreateFileW(fileName, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (hDumpFile == INVALID_HANDLE_VALUE)
		{
			utils::CLogger::WriteEmergencyLogToStderr("event=crash_dump_failed | error=%lu\n", GetLastError());
			return EXCEPTION_EXECUTE_HANDLER;
		}

		// 같은 프로세스 안에서 쓰므로 예외 정보의 포인터는 이 프로세스 기준(ClientPointers = FALSE)이다.
		MINIDUMP_EXCEPTION_INFORMATION miniDumpExceptionInformation{};
		miniDumpExceptionInformation.ThreadId = GetCurrentThreadId();
		miniDumpExceptionInformation.ExceptionPointers = pExceptionPointer;
		miniDumpExceptionInformation.ClientPointers = FALSE;

		// 전체 메모리에 핸들, 스레드 시간·상태, 내린 DLL 목록을 더한다.
		const auto dumpType = static_cast<MINIDUMP_TYPE>(MiniDumpWithFullMemory | MiniDumpWithHandleData | MiniDumpWithThreadInfo
			| MiniDumpWithUnloadedModules);
		const BOOL isWritten = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hDumpFile, dumpType,
			&miniDumpExceptionInformation, NULL, NULL);
		const DWORD error = GetLastError();
		CloseHandle(hDumpFile);
		if (isWritten)
		{
			utils::CLogger::WriteEmergencyLogToStderr("event=crash_dump_saved | dump=%ls\n", fileName);
		}
		else
		{
			utils::CLogger::WriteEmergencyLogToStderr("event=crash_dump_failed | error=0x%08lX\n", error);
		}
		return EXCEPTION_EXECUTE_HANDLER;
	}

	static void MyInvalidParameterHandler(const wchar_t *pExpression, const wchar_t *pFunction, const wchar_t *pFile,
		unsigned int line, uintptr_t pReserved)
	{
		Crash();
	}

	static int CustomReportHook(int ireposttype, char *pMessage, int *pReturnvalue)
	{
		Crash();
		return true;
	}

	static void MyPurecallHandler(void)
	{
		Crash();
	}

	static void MyAbortHandler(int signal)
	{
		Crash();
	}

private:
	inline static volatile LONG sm_isDumping = 0;
};
}
