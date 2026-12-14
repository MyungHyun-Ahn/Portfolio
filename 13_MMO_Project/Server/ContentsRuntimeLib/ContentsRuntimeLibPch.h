#pragma once

// windows.h의 min/max 매크로를 막는다.
#ifndef NOMINMAX
#define NOMINMAX
#endif
// 기존 MHLib 헤더의 미사용 인자·정렬 패딩 경고와 로더의 경고 억제가 이 프로젝트 코드로 퍼지지 않게 격리한다.
#pragma warning(push)
#pragma warning(disable: 4100 4324)
#include "MHLib/MHLibPch.h"
#include "MHLib/utils/CScopedExecutionTimer.h"
#pragma warning(pop)

#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <semaphore>
#include <utility>

// 설정과 런타임 생성자가 쓰는 정책 목록. 정책이 추가될 때만 바뀐다.
#include "DelegatePolicies/EDelegatePolicy.h"
