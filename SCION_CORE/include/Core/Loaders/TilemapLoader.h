#pragma once
#include "Core/Loaders/GameObjectFile.h"
#include "Core/Loaders/TilemapFile.h"
#include <entt/entt.hpp>
#include <sol/sol.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace Scion::Core
{
namespace ECS
{
class Registry;
}
struct Canvas;
enum class EMapType;
} // namespace Scion::Core

namespace Scion::Core::Loaders
{

struct TileCollectStats;

/* Where a packaged game keeps its tilemaps, relative to the game folder. */
inline constexpr const char* PACKAGED_TILEMAP_FOLDER{ "assets/tilemaps" };

/* Where a packaged game keeps its game object files, relative to the game folder. */
inline constexpr const char* PACKAGED_OBJECT_FOLDER{ "assets/objects" };

/* The group name of the game objects that the tile collider upgrade creates. */
inline constexpr const char* LEGACY_TILE_COLLIDER_GROUP{ "LegacyTileColliders" };

struct LegacyColliderResult
{
	/* Tiles that had a collider, circle collider or physics. */
	size_t tilesWithColliders{ 0 };
	/* Game objects created, with the name that each one got. */
	std::vector<std::pair<std::string, entt::entity>> objects{};
};

struct GameObjectBuildStats
{
	/* Game objects created. */
	size_t objects{ 0 };
	/* Sprites whose texture is not in the asset manager. They keep UVs of 0. */
	size_t spritesWithMissingTexture{ 0 };
};

class TilemapLoader
{
  public:
	TilemapLoader() = default;
	~TilemapLoader() = default;

	/**
	 * @brief Creates one tile entity for every tile in the tilemap data.
	 *
	 * Each tile gets a Transform, Sprite and Tile component, and an Animation component if its palette entry is
	 * animated. The tile size and the iso flag come from the data, so no canvas is needed. Textures come from the
	 * asset manager. A missing texture is logged once and its tiles are still created with their stored UVs.
	 * Animated tiles start in sync with currentFrame 0, and get their unpadded UV and texel values from the texture.
	 *
	 * @param registry    The ECS registry to add the tile entities to.
	 * @param data        The tilemap data, as read from a .stm file.
	 * @return The number of tile entities created.
	 */
	size_t BuildEntities( Scion::Core::ECS::Registry& registry, const TilemapData& data );

	/**
	 * @brief Collects every tile entity of the registry into tilemap data, ready for TilemapFile::Write.
	 *
	 * Tile colliders and physics are not part of the data. Hidden tiles are collected too. On an iso map the
	 * sprite iso cell is stored, because the tile tool position is not the inverse of the cell lookup.
	 *
	 * @param registry    The ECS registry with the tile entities.
	 * @param canvas      The scene canvas. Only the tile size is used.
	 * @param eMapType    Grid or iso map.
	 * @param pStats      Optional counts of tiles, overrides and palette entries.
	 */
	TilemapData CollectTilemapData( Scion::Core::ECS::Registry& registry, const Scion::Core::Canvas& canvas,
									Scion::Core::EMapType eMapType, TileCollectStats* pStats = nullptr );

	/**
	 * @brief True if the path is a binary .stm tilemap. Any other extension is the old JSON tilemap.
	 */
	static bool IsStmFile( const std::string& sTilemapFile );

	/**
	 * @brief Saves the tiles of the registry to a .stm file. Colliders and physics are not saved.
	 *
	 * The file is written to a temp file first and then renamed, so a crash cannot damage the old file.
	 *
	 * @param registry        The ECS registry containing tile entities.
	 * @param sTilemapFile    The destination .stm file.
	 * @param canvas          The scene canvas. Only the tile size is used.
	 * @param eMapType        Grid or iso map.
	 * @param pStats          Optional counts of tiles, overrides and palette entries.
	 * @return true if the file was written.
	 */
	bool SaveTilemapStm( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile,
						 const Scion::Core::Canvas& canvas, Scion::Core::EMapType eMapType,
						 TileCollectStats* pStats = nullptr );

	/**
	 * @brief Loads a .stm file and creates its tile entities. A 0 byte file is an empty map.
	 * @return false if the file is missing or damaged. The reason is logged and no tile is created.
	 */
	bool LoadTilemapStm( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile );

	/**
	 * @brief Saves a tilemap. A .stm path gets the binary format. Any other path gets the old JSON format,
	 * which only happens for a scene whose upgrade did not finish.
	 */
	bool SaveTilemapFile( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile,
						  const Scion::Core::Canvas& canvas, Scion::Core::EMapType eMapType );

	/**
	 * @brief Loads a tilemap. A .stm path is read as binary, anything else as the old JSON format.
	 */
	bool LoadTilemapFile( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile );

	/**
	 * @brief Counts the tiles that still have a collider, circle collider or physics component.
	 * Only tiles loaded from an old JSON tilemap can have them.
	 */
	static size_t CountLegacyColliderTiles( Scion::Core::ECS::Registry& registry );

	/**
	 * @brief Removes the collider, circle collider and physics components from every tile.
	 *
	 * With bConvert set, each of those tiles first gets one new game object with the same transform and the
	 * same components, in the group LegacyTileColliders, named TileCollider_<n>.
	 *
	 * @param registry       The registry with the tiles.
	 * @param bConvert       Create the game objects. False only drops the components.
	 * @param isNameTaken    Optional. Return true for a name that is already used, and it is skipped.
	 */
	static LegacyColliderResult ConvertLegacyTileColliders(
		Scion::Core::ECS::Registry& registry, bool bConvert,
		const std::function<bool( const std::string& )>& isNameTaken = {} );

	/**
	 * @brief The file name of a scene tilemap in a package, for example main_tilemap.stm.
	 */
	static std::string GetPackagedTilemapName( const std::string& sSceneName );

	/**
	 * @brief The path of a scene tilemap in a packaged game, relative to the game folder.
	 * Example: assets/tilemaps/main_tilemap.stm
	 */
	static std::string GetPackagedTilemapPath( const std::string& sSceneName );

	/**
	 * @brief The file name of the game objects of a scene in a package, for example main_objects.sgo.
	 */
	static std::string GetPackagedObjectName( const std::string& sSceneName );

	/**
	 * @brief The path of the game objects of a scene in a packaged game, relative to the game folder.
	 * Example: assets/objects/main_objects.sgo
	 */
	static std::string GetPackagedObjectPath( const std::string& sSceneName );

	/**
	 * @brief True if the path is a binary .sgo game object file. Any other extension is the old JSON object file.
	 */
	static bool IsSgoFile( const std::string& sObjectFile );

	/**
	 * @brief Collects every game object of the registry into data, ready for GameObjectFile::Write.
	 *
	 * Tiles and uneditable entities are not game objects. UVs are not collected, they are rebuilt from the
	 * texture on load. Relationships become indices into the returned list, so duplicate names are fine.
	 * Physics position, scale, box size and offset are not collected, physics init sets them every time.
	 */
	GameObjectData CollectGameObjectData( Scion::Core::ECS::Registry& registry );

	/**
	 * @brief Creates one entity for every record of the data, with its components and relationships.
	 *
	 * Sprite UVs, and the unpadded UV and texel values that the animation system needs, are generated from
	 * the texture in the asset manager. A missing texture is logged once and its sprites keep UVs of 0.
	 *
	 * @return The number of entities created.
	 */
	size_t BuildGameObjects( Scion::Core::ECS::Registry& registry, const GameObjectData& data,
							 GameObjectBuildStats* pStats = nullptr );

	/**
	 * @brief Saves the game objects of the registry to a .sgo file.
	 * The file is written to a temp file first and then renamed, so a crash cannot damage the old file.
	 * @return false if the data is invalid (the object is named in the log) or the file could not be written.
	 */
	bool SaveGameObjectsSgo( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile );

	/**
	 * @brief Loads a .sgo file and creates its game objects. A 0 byte file is an empty list.
	 * @return false if the file is missing or damaged. The reason is logged and no object is created.
	 */
	bool LoadGameObjectsSgo( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile );

	/**
	 * @brief Saves game objects. A .sgo path gets the binary format. Any other path gets the old JSON format,
	 * which only happens for a scene whose upgrade did not finish.
	 */
	bool SaveGameObjectFile( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile );

	/**
	 * @brief Loads game objects. A .sgo path is read as binary, anything else as the old JSON format.
	 */
	bool LoadGameObjectFile( Scion::Core::ECS::Registry& registry, const std::string& sObjectFile );

	/**
	 * @brief Rebuilds the UVs of every game object sprite from its texture.
	 *
	 * With bWarnOnDifference set, a sprite whose stored UVs differ from the generated ones is reported by object
	 * name, and the generated ones are used. Animated objects are not reported, their UVs move with the frame.
	 * A sprite with a missing texture keeps its UVs and the texture is logged once.
	 *
	 * @return The number of sprites that were rebuilt.
	 */
	static size_t RebuildGameObjectUVs( Scion::Core::ECS::Registry& registry, bool bWarnOnDifference );

  private:
	/**
	 * @brief Serializes all tile entities from the ECS registry to a JSON tilemap file.
	 *
	 * Iterates over tile entities in the registry and serializes their components to a JSON file.
	 * Components include Transform, Sprite, and optional colliders, animation, and physics.
	 *
	 * @param registry        The ECS registry containing tile entities.
	 * @param sTilemapFile    The destination JSON file path to save the tilemap data.
	 * @return true if the tilemap was saved successfully, false otherwise.
	 */
	bool SaveTilemapJSON( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile );

	/**
	 * @brief Deserializes tile entities from a JSON tilemap file into the ECS registry.
	 *
	 * Reads tile data from the specified JSON file and reconstructs each tile entity
	 * with its respective components in the ECS registry.
	 *
	 * @param registry        The ECS registry where tile entities will be created.
	 * @param sTilemapFile    The source JSON file path containing the tilemap data.
	 * @return true if the tilemap was loaded successfully, false otherwise.
	 */
	bool LoadTilemapJSON( Scion::Core::ECS::Registry& registry, const std::string& sTilemapFile );

	/**
	 * @brief Serializes all non-tile, non-uneditable game objects from the ECS registry to a JSON file.
	 *
	 * Serializes components such as Transform, Sprite, Collider, Animation, Physics, Text, UI, and Relationship.
	 * The file represents the game object layout and hierarchy for scene reconstruction.
	 *
	 * @param registry          The ECS registry containing game objects.
	 * @param sObjectMapFile    The destination JSON file path to save the game objects.
	 * @return true if the game objects were saved successfully, false otherwise.
	 */
	bool SaveObjectMapJSON( Scion::Core::ECS::Registry& registry, const std::string& sObjectMapFile );

	/**
	 * @brief Deserializes game objects from a JSON file into the ECS registry, including hierarchy.
	 *
	 * Reconstructs entities with their components and re-links parent/child/sibling relationships.
	 * Supports components like Transform, Sprite, Collider, Animation, Physics, Text, UI, and Identification.
	 *
	 * @param registry          The ECS registry where game objects will be created.
	 * @param sObjectMapFile    The source JSON file path containing the game object data.
	 * @return true if game objects were loaded successfully, false otherwise.
	 */
	bool LoadObjectMapJSON( Scion::Core::ECS::Registry& registry, const std::string& sObjectMapFile );
};

/*
 * We cannot just save the entity IDs for relationships since they are not guaranteed to be the same
 * by entt; however, we can try to guarantee for each scene that the entity has a unique tag.
 */
struct SaveRelationship
{
	// entt::entity self{ entt::null };
	std::string sParent{};
	std::string sNextSibling{};
	std::string sPrevSibling{};
	std::string sFirstChild{};
};

} // namespace Scion::Core::Loaders
