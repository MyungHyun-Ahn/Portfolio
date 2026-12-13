#pragma once

#include "../Common/AssetPathRules.h"

namespace GameData::Client::Effect
{
	class CEffectTable final : public CEffectTableBase
	{
	public:
		// 모든 테이블을 읽은 뒤 필요한 파생 데이터를 준비한다.
		[[nodiscard]]
		bool Init() override
		{
			m_assetPaths.clear();
			m_assetPaths.reserve(GetRows().size());
			for (const auto& entry : GetRows())
			{
				m_assetPaths.push_back(&entry.second.GetAssetPath());
			}
			return true;
		}

		// 현재 묶음의 모든 이펙트 에셋 경로. 진입 때 미리 읽는 데 쓴다. 묶음이 없으면 nullptr이다.
		[[nodiscard]]
		static const std::vector<const std::string*>* GetAssetPaths() noexcept
		{
			const auto* pTable = static_cast<const CEffectTable*>(GetCurrentTable());
			return pTable != nullptr ? &pTable->m_assetPaths : nullptr;
		}

		// 에셋 경로가 프로젝트 에셋의 오브젝트 경로이고, 크기 배율과 재생 속도는 0보다 크며, 원본 아트 치수는 0 이상인지 확인한다.
		// 빔 끝 파라미터 이름을 적었다면 비어 있지 않아야 한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				const auto& row = entry.second;
				if (!IsAssetObjectPath(row.GetAssetPath()) || !(row.GetScaleX() > 0) || !(row.GetScaleY() > 0) || !(row.GetScaleZ() > 0) ||
					!(row.GetPlaybackRate() > 0) || !(row.GetArtRadiusCm() >= 0) || !(row.GetArtLengthCm() >= 0) || !(row.GetArtWidthCm() >= 0))
				{
					return false;
				}
				const auto& beamEndParam = row.GetBeamEndParam();
				if (beamEndParam.has_value() && beamEndParam->empty())
				{
					return false;
				}
			}
			return true;
		}

	private:
		std::vector<const std::string*> m_assetPaths;
	};
}
