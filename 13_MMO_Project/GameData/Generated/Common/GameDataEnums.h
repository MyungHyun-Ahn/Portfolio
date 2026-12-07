#pragma once

namespace GameData
{
	enum class EObjectType : std::uint32_t
	{
		Character = 1u,
		Monster = 2u,
	};

	enum class EResultCode : std::uint32_t
	{
		Success = 0u,
		Rejected = 1u,
		InvalidLoginId = 2u,
		DuplicateLogin = 3u,
	};

	enum class Language : std::uint32_t
	{
		Korean = 1u,
		English = 2u,
	};

	enum class MapType : std::uint32_t
	{
		Town = 1u,
		Field = 2u,
	};

	enum class PlacementType : std::uint32_t
	{
		Spawner = 1u,
	};
}
