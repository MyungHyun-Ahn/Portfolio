#pragma once

// 클라이언트 공용 코드의 컨테이너 별칭이다. UE 모듈이 이 디렉터리를 include 경로로 쓰므로 흔한 이름 Types.h를 피한다.
namespace GameClientLib
{
	struct SObservedObject;

	// 화면에 보이는 주변 객체를 NetEntityId로 찾는다.
	using ObservedObjectUMap = std::unordered_map<std::uint64_t, SObservedObject>;
	// 이동 중인 주변 객체의 이동 상태를 NetEntityId로 찾는다.
	using MovingObjectUMap = std::unordered_map<std::uint64_t, GameCoreLib::Movement::CMovementComponent>;
}
