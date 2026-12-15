#pragma once

// 포팅 코드(MHLib) 헤더의 W4 경고는 GameServer PCH와 같은 방식으로 이 구간에서만 끈다.
#pragma warning(push)
#pragma warning(disable: 4100 4324)
#include "GameClientLib/pch.h"
#pragma warning(pop)
#include <array>
#include <cassert>
#include <deque>
#include <filesystem>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "DummyClientTypes.h"
