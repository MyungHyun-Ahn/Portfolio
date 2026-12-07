#pragma once

namespace GameData::Client::ServerList
{
	class CServerTable final : public CServerTableBase
	{
	public:
		// 로그인 화면 목록 순서(ServerId 오름차순)를 미리 만든다.
		[[nodiscard]]
		bool Init() override
		{
			m_orderedRows.clear();
			m_orderedRows.reserve(GetRows().size());
			for (const auto& entry : GetRows())
			{
				m_orderedRows.push_back(&entry.second);
			}
			std::sort(m_orderedRows.begin(), m_orderedRows.end(),
				[](const SServerRow* pLeft, const SServerRow* pRight) { return pLeft->GetServerId() < pRight->GetServerId(); });
			return true;
		}

		// 접속 주소가 점 네 개로 나뉜 IPv4(0.0.0.0 제외)이고, 이름의 문자열 키가 있는 행을 가리키는지 확인한다.
		[[nodiscard]]
		bool Validate() const override
		{
			for (const auto& entry : GetRows())
			{
				if (!isSpecificIpv4(entry.second.GetIp()) || Localization::CStringTableBase::Find(entry.second.GetNameStringId()) == nullptr)
				{
					return false;
				}
			}
			return true;
		}

		// 현재 묶음의 서버 목록(ServerId 오름차순). 묶음이 없으면 nullptr이다.
		[[nodiscard]]
		static const std::vector<const SServerRow*>* GetOrderedRows() noexcept
		{
			const auto* pTable = static_cast<const CServerTable*>(GetCurrentTable());
			return pTable != nullptr ? &pTable->m_orderedRows : nullptr;
		}

	private:
		[[nodiscard]]
		static bool isSpecificIpv4(const std::string& ip) noexcept
		{
			int dotCount = 0;
			int octet = -1;		// 현재 칸의 값. -1이면 아직 숫자가 없다.
			bool isAllZero = true;
			for (const char ch : ip)
			{
				if (ch == '.')
				{
					if (octet < 0 || ++dotCount > 3)
					{
						return false;
					}
					octet = -1;
					continue;
				}
				if (ch < '0' || ch > '9' || octet == 0)
				{
					return false;	// 숫자가 아니거나 앞자리가 0인 칸(예: 01)
				}
				octet = (octet < 0 ? 0 : octet * 10) + (ch - '0');
				if (octet > 255)
				{
					return false;
				}
				isAllZero = isAllZero && octet == 0;
			}
			return dotCount == 3 && octet >= 0 && !isAllZero;
		}

	private:
		std::vector<const SServerRow*> m_orderedRows;
	};
}
