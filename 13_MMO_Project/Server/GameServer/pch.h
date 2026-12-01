#pragma once

// 기존 네트워크 헤더의 정렬 패딩, 콜백 인자 및 Release 진단 변수 경고만 격리한다.
#pragma warning(push)
#pragma warning(disable: 4100 4189 4324)
#include "NetworkCommonLibPch.h"
#include "COverlappedAllocator.h"
#include <optional>

namespace ServerNetworkLib
{
	using namespace NetworkCommonLib;
}

#include "CServer.h"
#include "SServerNetworkSettings.h"
#pragma warning(pop)
#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
