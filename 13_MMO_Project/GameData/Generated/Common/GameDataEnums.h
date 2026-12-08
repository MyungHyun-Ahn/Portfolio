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

	enum class SkillAreaAnchor : std::uint32_t
	{
		Caster = 1u,
		Point = 2u,
	};

	enum class SkillAreaShape : std::uint32_t
	{
		None = 0u,
		Circle = 1u,
		Cone = 2u,
		Rectangle = 3u,
	};

	enum class SkillTargeting : std::uint32_t
	{
		Target = 1u,
		AutoTarget = 2u,
		NonTarget = 3u,
	};
}
