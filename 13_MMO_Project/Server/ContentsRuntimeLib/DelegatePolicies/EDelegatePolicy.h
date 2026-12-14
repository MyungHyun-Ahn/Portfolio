#pragma once

namespace ContentsRuntimeLib::DelegatePolicies
{
	// 자동 인계 정책 목록. 설정 DELEGATE_POLICY의 값이며, None이면 인계 스케줄러를 등록하지 않는다.
	// 정책을 추가하면 이 목록, 설정 파싱, CContentsRuntime::Start()의 생성 분기를 함께 고친다.
	enum class EDelegatePolicy
	{
		None,
		PersistentOverload
	};
}
