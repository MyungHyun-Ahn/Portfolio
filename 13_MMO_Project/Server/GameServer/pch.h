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
#include <numbers>
#include <shared_mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// 이 프로젝트 밖의 헤더(다른 라이브러리, 생성 헤더)를 모두 둔다. GameServer의 .cpp는 여기 없는 GameServer 헤더만 include한다.
// - 생성 헤더(패킷·DB·GameData)는 바뀌면 대부분의 .cpp가 어차피 다시 컴파일되므로 PCH에 두어 매 빌드의 파싱을 줄인다.
// - GameServer 자체 헤더는 자주 바뀌므로 넣지 않는다. 넣으면 헤더 하나를 고칠 때마다 PCH와 모든 .cpp가 다시 컴파일된다.
#include <pdh.h>
#include "MHLib/serialization/ISerializable.h"
#include "MHLib/utils/SLoggingSettings.h"
#include "GameCoreLibPch.h"
#include "ContentsRuntimeLibPch.h"
#include "IContents.h"
#include "CContentsHandle.h"
#include "CContentsRuntime.h"
#include "SContentsRuntimeSettings.h"
#include "SMetricsSettings.h"
#include "MetricsSnapshot.h"
#include "CMetricsExporter.h"
#include "CSystemMetrics.h"
#include "ServerMetrics.h"

// 생성 헤더와 그 짝인 수기 헤더
#include "IncludePacketAll.g.h"
#include "PacketTypes.g.h"
#include "IServerPacketHandler.g.h"
#include "ServerPacketDispatch.g.h"
#include "ServerPacketSend.g.h"
#include "Packet/Game/Custom/GameProtocol.h"
#include "IncludeDbAll.h"
#include "DbPacketConversions.h"
#include "GameDataEnums.h"
#include "Server/GameDataAll.g.h"
#include "Tables/Common/SkillHitArea.h"
#include "Tables/Server/ObjectBody.h"

// 프로젝트 공통 타입 이름. 클래스를 추가하거나 이름을 바꿀 때만 변한다.
#include "Types.h"
