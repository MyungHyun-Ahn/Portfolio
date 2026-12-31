#pragma once

namespace GameData::Client
{
	class CGameDataTables
	{
		friend class ::GameData::Client::Player::CCharacterBaseStatsTableBase;
		friend class ::GameData::Client::Effect::CEffectTableBase;
		friend class ::GameData::Client::Global::CGlobalKeyTableBase;
		friend class ::GameData::Client::World::CMapTableBase;
		friend class ::GameData::Client::Monster::CMonsterTableBase;
		friend class ::GameData::Client::ServerList::CServerTableBase;
		friend class ::GameData::Client::Skill::CSkillTableBase;
		friend class ::GameData::Client::Localization::CStringTableBase;

	public:
		// 소유한 테이블이 사라지기 전에 정적 조회를 해제한다.
		~CGameDataTables()
		{
			m_hasLoadedTables = false;
			m_tables = {};
			sm_pTables = nullptr;
		}

		// 워커 시작 전에 전체 Load, 전체 Init, 전체 Validate를 순서대로 실행한다.
		[[nodiscard]]
		static std::unique_ptr<CGameDataTables> Load(const std::filesystem::path& dataDirectory)
		{
			using ::MHLib::utils::CLogger;
			using ::MHLib::utils::ELogLevel;

			auto* pLogger = CLogger::GetInstance();
			if (dataDirectory.empty() || sm_pTables != nullptr)
			{
				pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
					L"event=game_data_bundle_rejected target=Client reason=%ls | 게임 데이터 로드를 시작할 수 없습니다.",
					dataDirectory.empty() ? L"empty_directory" : L"bundle_already_exists");
				return nullptr;
			}

			auto pTables = std::unique_ptr<CGameDataTables>(new CGameDataTables());
			sm_pTables = pTables.get();
			CGameDataReader::SetDataDirectory(dataDirectory);
			pTables->m_tables =
			{{
				{ "Player/CharacterBaseStats.cdat",
					std::make_unique<::GameData::Client::Player::CCharacterBaseStatsTable>() },
				{ "Effect/Effect.cdat",
					std::make_unique<::GameData::Client::Effect::CEffectTable>() },
				{ "Global/GlobalKey.cdat",
					std::make_unique<::GameData::Client::Global::CGlobalKeyTable>() },
				{ "World/Map.cdat",
					std::make_unique<::GameData::Client::World::CMapTable>() },
				{ "Monster/Monster.cdat",
					std::make_unique<::GameData::Client::Monster::CMonsterTable>() },
				{ "ServerList/Server.cdat",
					std::make_unique<::GameData::Client::ServerList::CServerTable>() },
				{ "Skill/Skill.cdat",
					std::make_unique<::GameData::Client::Skill::CSkillTable>() },
				{ "Localization/String.cdat",
					std::make_unique<::GameData::Client::Localization::CStringTable>() },
			}};

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Load(dataDirectory / table.m_pRelativePath))
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Client stage=load file=%hs | 게임 데이터 로드 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Client stage=load file=%hs | 게임 데이터 로드 완료.",
					table.m_pRelativePath);
			}
			pTables->m_hasLoadedTables = true;
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Client stage=load tables=%zu | 전체 게임 데이터 로드 성공.",
				pTables->m_tables.size());

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Init())
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Client stage=init file=%hs | 게임 데이터 초기화 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Client stage=init file=%hs | 게임 데이터 초기화 완료.",
					table.m_pRelativePath);
			}
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Client stage=init tables=%zu | 전체 게임 데이터 초기화 성공.",
				pTables->m_tables.size());

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Validate())
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Client stage=validate file=%hs | 게임 데이터 검증 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Client stage=validate file=%hs | 게임 데이터 검증 완료.",
					table.m_pRelativePath);
			}
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Client stage=validate tables=%zu | 전체 게임 데이터 검증 성공.",
				pTables->m_tables.size());

			return pTables;
		}

	private:
		CGameDataTables() = default;

		// 전체 로드가 끝난 묶음에서만 생성된 배열 위치로 테이블을 찾는다.
		[[nodiscard]]
		static const IGameDataTable* getTable(std::size_t index) noexcept
		{
			if (sm_pTables == nullptr || !sm_pTables->m_hasLoadedTables)
			{
				return nullptr;
			}
			return sm_pTables->m_tables[index].m_pTable.get();
		}

	private:
		struct STableEntry
		{
			const char* m_pRelativePath;
			std::unique_ptr<IGameDataTable> m_pTable;
		};

		inline static const CGameDataTables* sm_pTables = nullptr;
		std::array<STableEntry, 8> m_tables{};
		bool m_hasLoadedTables = false;
	};
}

namespace GameData::Client::Player
{
	inline const CCharacterBaseStatsTableBase* CCharacterBaseStatsTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CCharacterBaseStatsTableBase*>(::GameData::Client::CGameDataTables::getTable(0));
	}

	inline const SCharacterBaseStatsRow* CCharacterBaseStatsTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::Effect
{
	inline const CEffectTableBase* CEffectTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CEffectTableBase*>(::GameData::Client::CGameDataTables::getTable(1));
	}

	inline const SEffectRow* CEffectTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::Global
{
	inline const CGlobalKeyTableBase* CGlobalKeyTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CGlobalKeyTableBase*>(::GameData::Client::CGameDataTables::getTable(2));
	}

	inline const SGlobalKeyRow* CGlobalKeyTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::World
{
	inline const CMapTableBase* CMapTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMapTableBase*>(::GameData::Client::CGameDataTables::getTable(3));
	}

	inline const SMapRow* CMapTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::Monster
{
	inline const CMonsterTableBase* CMonsterTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMonsterTableBase*>(::GameData::Client::CGameDataTables::getTable(4));
	}

	inline const SMonsterRow* CMonsterTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::ServerList
{
	inline const CServerTableBase* CServerTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CServerTableBase*>(::GameData::Client::CGameDataTables::getTable(5));
	}

	inline const SServerRow* CServerTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::Skill
{
	inline const CSkillTableBase* CSkillTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CSkillTableBase*>(::GameData::Client::CGameDataTables::getTable(6));
	}

	inline const SSkillRow* CSkillTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}

namespace GameData::Client::Localization
{
	inline const CStringTableBase* CStringTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CStringTableBase*>(::GameData::Client::CGameDataTables::getTable(7));
	}

	inline const SStringRow* CStringTableBase::Find(std::uint32_t id)
	{
		const auto* pTable = GetCurrentTable();
		if (pTable == nullptr)
		{
			return nullptr;
		}
		const auto iter = pTable->m_rows.find(id);
		return iter == pTable->m_rows.end() ? nullptr : &iter->second;
	}
}
