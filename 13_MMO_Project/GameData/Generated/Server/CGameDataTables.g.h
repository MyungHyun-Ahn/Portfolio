#pragma once

namespace GameData::Server
{
	class CGameDataTables
	{
		friend class ::GameData::Server::Player::CCharacterBaseStatsTableBase;
		friend class ::GameData::Server::GameCheck::CGameCheckKeyTableBase;
		friend class ::GameData::Server::Global::CGlobalKeyTableBase;
		friend class ::GameData::Server::World::CMapTableBase;
		friend class ::GameData::Server::Placement::CMapPlacementTableBase;
		friend class ::GameData::Server::Placement::CMapSpawnerPlacementTableBase;
		friend class ::GameData::Server::Monster::CMonsterTableBase;
		friend class ::GameData::Server::Monster::CMonsterSkillTableBase;
		friend class ::GameData::Server::Skill::CSkillTableBase;
		friend class ::GameData::Server::Spawner::CSpawnGroupTableBase;
		friend class ::GameData::Server::Spawner::CSpawnGroupMonsterTableBase;
		friend class ::GameData::Server::Spawner::CSpawnerTableBase;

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
					L"event=game_data_bundle_rejected target=Server reason=%ls | 게임 데이터 로드를 시작할 수 없습니다.",
					dataDirectory.empty() ? L"empty_directory" : L"bundle_already_exists");
				return nullptr;
			}

			auto pTables = std::unique_ptr<CGameDataTables>(new CGameDataTables());
			sm_pTables = pTables.get();
			CGameDataReader::SetDataDirectory(dataDirectory);
			pTables->m_tables =
			{{
				{ "Player/CharacterBaseStats.sdat",
					std::make_unique<::GameData::Server::Player::CCharacterBaseStatsTable>() },
				{ "GameCheck/GameCheckKey.sdat",
					std::make_unique<::GameData::Server::GameCheck::CGameCheckKeyTable>() },
				{ "Global/GlobalKey.sdat",
					std::make_unique<::GameData::Server::Global::CGlobalKeyTable>() },
				{ "World/Map.sdat",
					std::make_unique<::GameData::Server::World::CMapTable>() },
				{ "Placement/MapPlacement.sdat",
					std::make_unique<::GameData::Server::Placement::CMapPlacementTable>() },
				{ "Placement/MapSpawnerPlacement.sdat",
					std::make_unique<::GameData::Server::Placement::CMapSpawnerPlacementTable>() },
				{ "Monster/Monster.sdat",
					std::make_unique<::GameData::Server::Monster::CMonsterTable>() },
				{ "Monster/MonsterSkill.sdat",
					std::make_unique<::GameData::Server::Monster::CMonsterSkillTable>() },
				{ "Skill/Skill.sdat",
					std::make_unique<::GameData::Server::Skill::CSkillTable>() },
				{ "Spawner/SpawnGroup.sdat",
					std::make_unique<::GameData::Server::Spawner::CSpawnGroupTable>() },
				{ "Spawner/SpawnGroupMonster.sdat",
					std::make_unique<::GameData::Server::Spawner::CSpawnGroupMonsterTable>() },
				{ "Spawner/Spawner.sdat",
					std::make_unique<::GameData::Server::Spawner::CSpawnerTable>() },
			}};

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Load(dataDirectory / table.m_pRelativePath))
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Server stage=load file=%hs | 게임 데이터 로드 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Server stage=load file=%hs | 게임 데이터 로드 완료.",
					table.m_pRelativePath);
			}
			pTables->m_hasLoadedTables = true;
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Server stage=load tables=%zu | 전체 게임 데이터 로드 성공.",
				pTables->m_tables.size());

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Init())
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Server stage=init file=%hs | 게임 데이터 초기화 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Server stage=init file=%hs | 게임 데이터 초기화 완료.",
					table.m_pRelativePath);
			}
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Server stage=init tables=%zu | 전체 게임 데이터 초기화 성공.",
				pTables->m_tables.size());

			for (const auto& table : pTables->m_tables)
			{
				if (!table.m_pTable->Validate())
				{
					pLogger->WriteLog(ELogLevel::Error, L"GameData", 0, std::source_location::current(),
						L"event=game_data_table_failed target=Server stage=validate file=%hs | 게임 데이터 검증 실패.",
						table.m_pRelativePath);
					return nullptr;
				}
				pLogger->WriteLog(ELogLevel::Debug, L"GameData", 0, std::source_location::current(),
					L"event=game_data_table_completed target=Server stage=validate file=%hs | 게임 데이터 검증 완료.",
					table.m_pRelativePath);
			}
			pLogger->WriteLog(ELogLevel::Info, L"GameData", 0, std::source_location::current(),
				L"event=game_data_stage_completed target=Server stage=validate tables=%zu | 전체 게임 데이터 검증 성공.",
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
		std::array<STableEntry, 12> m_tables{};
		bool m_hasLoadedTables = false;
	};
}

namespace GameData::Server::Player
{
	inline const CCharacterBaseStatsTableBase* CCharacterBaseStatsTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CCharacterBaseStatsTableBase*>(::GameData::Server::CGameDataTables::getTable(0));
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

namespace GameData::Server::GameCheck
{
	inline const CGameCheckKeyTableBase* CGameCheckKeyTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CGameCheckKeyTableBase*>(::GameData::Server::CGameDataTables::getTable(1));
	}

	inline const SGameCheckKeyRow* CGameCheckKeyTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Global
{
	inline const CGlobalKeyTableBase* CGlobalKeyTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CGlobalKeyTableBase*>(::GameData::Server::CGameDataTables::getTable(2));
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

namespace GameData::Server::World
{
	inline const CMapTableBase* CMapTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMapTableBase*>(::GameData::Server::CGameDataTables::getTable(3));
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

namespace GameData::Server::Placement
{
	inline const CMapPlacementTableBase* CMapPlacementTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMapPlacementTableBase*>(::GameData::Server::CGameDataTables::getTable(4));
	}

	inline const SMapPlacementRow* CMapPlacementTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Placement
{
	inline const CMapSpawnerPlacementTableBase* CMapSpawnerPlacementTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMapSpawnerPlacementTableBase*>(::GameData::Server::CGameDataTables::getTable(5));
	}

	inline const SMapSpawnerPlacementRow* CMapSpawnerPlacementTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Monster
{
	inline const CMonsterTableBase* CMonsterTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMonsterTableBase*>(::GameData::Server::CGameDataTables::getTable(6));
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

namespace GameData::Server::Monster
{
	inline const CMonsterSkillTableBase* CMonsterSkillTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CMonsterSkillTableBase*>(::GameData::Server::CGameDataTables::getTable(7));
	}

	inline const SMonsterSkillRow* CMonsterSkillTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Skill
{
	inline const CSkillTableBase* CSkillTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CSkillTableBase*>(::GameData::Server::CGameDataTables::getTable(8));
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

namespace GameData::Server::Spawner
{
	inline const CSpawnGroupTableBase* CSpawnGroupTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CSpawnGroupTableBase*>(::GameData::Server::CGameDataTables::getTable(9));
	}

	inline const SSpawnGroupRow* CSpawnGroupTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Spawner
{
	inline const CSpawnGroupMonsterTableBase* CSpawnGroupMonsterTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CSpawnGroupMonsterTableBase*>(::GameData::Server::CGameDataTables::getTable(10));
	}

	inline const SSpawnGroupMonsterRow* CSpawnGroupMonsterTableBase::Find(std::uint32_t id)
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

namespace GameData::Server::Spawner
{
	inline const CSpawnerTableBase* CSpawnerTableBase::GetCurrentTable() noexcept
	{
		return static_cast<const CSpawnerTableBase*>(::GameData::Server::CGameDataTables::getTable(11));
	}

	inline const SSpawnerRow* CSpawnerTableBase::Find(std::uint32_t id)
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
