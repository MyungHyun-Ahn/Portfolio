#pragma once

// 기존 네트워크 헤더의 정렬 패딩, 콜백 인자 및 Release 진단 변수 경고만 격리한다.
#pragma warning(push)
#pragma warning(disable: 4100 4189 4324)
#include "ServerNetworkLibPch.h"
#pragma warning(pop)
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// 이 프로젝트 밖에 있고 변경이 드문 헤더만 둔다. GameServer 헤더와 생성 헤더(.g.h, DB, GameData)는 넣지 않는다.
#include "MHLib/serialization/ISerializable.h"
#include "GameCoreLibPch.h"
#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "CContentsHandle.h"
#include "CContentsRuntime.h"

// 프로젝트 공통 타입 이름. 클래스를 추가하거나 이름을 바꿀 때만 변한다.
#include "Types.h"
