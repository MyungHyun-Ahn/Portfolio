#pragma once

// windows.h의 min/max 매크로를 막는다.
#ifndef NOMINMAX
#define NOMINMAX
#endif
// 기존 로더의 경고 억제가 이 프로젝트 코드로 퍼지지 않게 격리한다.
#pragma warning(push)
#include "MHLib/MHLibPch.h"
#pragma warning(pop)
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

// 외부 라이브러리. 내부에서 WinSock을 쓰므로 Windows 헤더 뒤에 둔다.
#include <httplib.h>
