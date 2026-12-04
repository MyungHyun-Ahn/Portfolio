#pragma once

namespace Game
{
	// View 구역 설정. 켜면 봇마다 시야 검증기(CViewValidator)를 붙인다.
	struct SViewConfig
	{
		bool m_isEnabled = true;
	};
}
