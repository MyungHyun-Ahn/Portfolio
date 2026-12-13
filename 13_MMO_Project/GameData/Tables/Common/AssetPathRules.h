#pragma once

#include <string>

namespace GameData
{
	// 프로젝트 에셋의 오브젝트 경로(/Game/폴더/이름.이름)인지 본다. 패키지 경로 뒤에 '.'과 오브젝트 이름이 붙어야 한다.
	// 그 에셋이 실제로 있는지는 데이터 검증에서 알 수 없다. 없으면 클라이언트가 표시하지 않거나 기본 표시를 쓴다.
	[[nodiscard]]
	inline bool IsAssetObjectPath(const std::string& path) noexcept
	{
		const auto dot = path.rfind('.');
		const auto slash = path.rfind('/');
		return path.starts_with("/Game/") && dot != std::string::npos && slash < dot && slash + 1 < dot && dot + 1 < path.size();
	}
}
