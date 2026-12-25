#pragma once

// 서버와 클라이언트가 함께 쓰는 라이브러리라 표준 라이브러리와 이 라이브러리의 헤더만 둔다.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <queue>
#include <span>
#include <vector>

#include "Geometry/SCoord2D.h"
#include "Movement/CMovementComponent.h"
#include "Math/Random.h"
#include "Math/CRandomSelector.h"
#include "Geometry/Shape.h"
#include "Combat/Damage.h"
#include "Navigation/SNavPolygon.h"
#include "Navigation/CAStar.h"
#include "Navigation/CNavMesh.h"
