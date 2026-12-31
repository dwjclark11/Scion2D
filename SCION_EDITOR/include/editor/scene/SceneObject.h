#pragma once
#include "Core/Scene/Scene.h"
#include "editor/utilities/EditorUtilities.h"
#include "editor/scene/SceneFolderManager.h"

#include <unordered_map>
#include <unordered_set>

namespace Scion::Core
{
class SpriteLayers;
}

namespace Scion::Editor::Events
{
struct NameChangeEvent;
}

namespace Scion::Editor
{

/**
 * SceneRuntimeData
 *
 * When running the scenes in the editor,
 * we don't actually change scenes, we change the data.
 *
 * Represents the accessible data for the currently loaded scene.
 */
struct SceneRuntimeData
{
	std::string sSceneName;
	std::string sDefaultMusic;
	Scion::Core::Canvas canvas;
	glm::vec3 ambient{ 1.f };
};

/*
 * Scenes used to store their own list of layers where the layer value was the index in that list.
 * This is only kept until the scene is migrated to the project layers and saved.
 */
struct LegacySceneLayer
{
	std::string sLayerName{};
	bool bVisible{ true };
	int index{ 0 };
};

struct SceneExportFiles
{
	/* The binary .stm tilemap and .sgo game objects. Only the data file is still Lua. */
	std::string sTilemapFile{};
	std::string sObjectFile{};
	std::string sDataFile{};

	bool IsValid() const
	{
		return !sTilemapFile.empty() && !sObjectFile.empty() && !sDataFile.empty() && fs::exists( sTilemapFile ) &&
			   fs::exists( sObjectFile ) && fs::exists( sDataFile );
	}
};

/* What to do with the colliders and physics of the tiles of an old tilemap. */
enum class ELegacyColliderChoice
{
	/* Create one game object per tile collider, then remove the components from the tile. */
	Convert,
	/* Remove the components from the tiles. */
	Drop
};

class SceneObject : public Scion::Core::Scene
{
  public:
	SceneObject( const std::string& sceneName, Scion::Core::EMapType eType = Scion::Core::EMapType::Grid );
	SceneObject( const std::string& sceneName, const std::string& sceneData );
	~SceneObject();

	/*
	 * @brief Copies the current tilemap and game objects to the the
	 * runtime registry. This is to be used when running a scene.
	 */
	void CopySceneToRuntime();

	/**
	 * @brief Copies the passed in scene to the current scene's runtime registry.
	 *
	 * @param sceneToCopy - A reference to the desired scene to copy.
	 */
	void CopySceneToRuntime( SceneObject& sceneToCopy );

	/*
	 * @brief Each scene might have it's own player start. So when changing the
	 * scenes while the scene is running, we need to copy to the current scenes
	 * runtime. We don't want to actually change the scenes. This will copy the
	 * player start from the desired scene to the current scenes registry.
	 * @param runtimeRegistry - The desired registry to copy the player start to.
	 */
	void CopyPlayerStartToRuntimeRegistry( Scion::Core::ECS::Registry& runtimeRegistry );

	/*
	 * @brief Clears the runtime registry.
	 */
	void ClearRuntimeScene();

	// Scene Tilemap Layer functions
	/*
	 * @brief Deletes all of the tiles (never game objects) that are on the desired layer value.
	 * The deletion can be undone. The layer definition in the project is not changed.
	 */
	bool ClearTileLayer( int layer );

	/*
	 * @brief Tile layers that are hidden in the editor. This is saved with the scene and is not game data.
	 */
	inline const std::unordered_set<int>& GetHiddenTileLayers() const { return m_HiddenTileLayers; }
	bool IsTileLayerHidden( int layer ) const;
	void SetTileLayerHidden( int layer, bool bHidden );

	/*
	 * @brief Old scenes stored their own layers. These functions move those layers into the
	 * project layers. The tiles are remapped by layer name when the scene loads.
	 */
	inline bool HasLegacyLayers() const { return !m_LegacyLayers.empty(); }
	inline const std::vector<LegacySceneLayer>& GetLegacyLayers() const { return m_LegacyLayers; }

	/*
	 * @brief Maps each legacy layer to a project layer by name. Layers that are missing from the project are added.
	 * Layers that were hidden in the old scene are added to the hidden tile layers.
	 * @return Returns true if the scene had legacy layers to migrate.
	 */
	bool MigrateLegacyLayers( Scion::Core::SpriteLayers& projectLayers );

	/**
	 * @brief Adds a new game object to the scene with a unique name and a default TransformComponent.
	 *
	 * Creates a new entity, assigns it a TransformComponent, and generates a unique name using the base
	 * tag "GameObject" with an incremented number if needed. The entity is then stored in the scene's
	 * tag-to-entity map.
	 *
	 * @return true Always returns true upon successful creation.
	 */
	bool AddGameObject();

	/**
	 * @brief Adds an existing entity to the scene with a specified tag.
	 *
	 * Inserts the given entity into the tag-to-entity map using the provided tag,
	 * ensuring the tag does not already exist. Logs an error and returns false if
	 * the tag is already in use.
	 *
	 * @param sTag The tag to associate with the entity.
	 * @param entity The entity to add, which must be valid (not entt::null).
	 * @return true if the entity was successfully added; false if the tag already exists.
	 */
	bool AddGameObjectByTag( const std::string& sTag, entt::entity entity );

	/**
	 * @brief Duplicates an existing game object by copying all of its components to a new entity.
	 *
	 * Searches for the given entity in the tag-to-entity map, and if found, creates a new entity
	 * in the registry and copies all of the original entity's components using registered meta functions.
	 * The duplicated entity is given a unique name based on the original tag and added to the map.
	 *
	 * @param entity The entity to duplicate.
	 * @return true if the duplication was successful; false if the original entity was not found in the map.
	 */
	bool DuplicateGameObject( entt::entity entity );

	/**
	 * @brief Deletes a game object and its hierarchy from the scene using the specified tag.
	 *
	 * Locates the entity associated with the given tag and removes it, along with any related child entities,
	 * from the registry using RelationshipUtils. All affected tags are then removed from the tag-to-entity map.
	 *
	 * @param sTag The tag identifying the entity to delete.
	 * @return true if the entity and its relationships were successfully removed; false if the tag was not found.
	 */
	bool DeleteGameObjectByTag( const std::string& sTag );

	/**
	 * @brief Deletes a game object and its hierarchy from the scene using the specified entity ID.
	 *
	 * Searches for the tag associated with the given entity, then removes the entity and any of its
	 * related children using RelationshipUtils. All corresponding tags are erased from the tag-to-entity map.
	 *
	 * @param entity The entity to delete.
	 * @return true if the entity and its relationships were successfully removed; false if the entity was not found.
	 */
	bool DeleteGameObjectById( entt::entity entity );

	virtual bool LoadScene() override;
	virtual bool UnloadScene( bool bSaveScene = true ) override;

	/*
	 * @brief An old .json tilemap that has tiles with colliders waits for the user to choose what happens
	 * to them. While it waits, nothing is written for this scene.
	 */
	inline bool IsTilemapUpgradePending() const { return m_bUpgradePending; }
	inline size_t GetPendingColliderTileCount() const { return m_PendingColliderTiles; }

	/*
	 * @brief Upgrades the old .json tilemap and game object files of the loaded scene to the binary .stm and .sgo
	 * formats. A scene that has only one old file upgrades just that one.
	 *
	 * The .stm is written first. Then the tile colliders are converted or dropped, and the .sgo is written so it
	 * includes the converted colliders. The scene data, tilemap and objects are saved, and each old file is renamed
	 * to .json.bak. If anything fails, the old files are not changed.
	 * @return true if the scene now uses the new files.
	 */
	bool UpgradeLegacyTilemap( ELegacyColliderChoice eChoice );

	/*
	 * @brief Closes the scene without writing anything. Used when the user cancels the upgrade.
	 */
	void CancelLegacyTilemapUpgrade();

	SceneExportFiles ExportSceneToLua( const std::string& sSceneName, const std::string& sExportPath,
									   Scion::Core::ECS::Registry& registry );

	/**
	 * @brief Checks whether a tag name already exists in the scene.
	 *
	 * Determines if the given tag is present in the tag-to-entity map.
	 *
	 * @param sTagName The tag name to check.
	 * @return true if the tag exists; false otherwise.
	 */
	bool CheckTagName( const std::string& sTagName );

	const entt::entity* GetHandleByTag( const std::string& tag ) const;

	inline const std::string& GetName() { return m_sSceneName; }
	inline SceneRuntimeData* GetRuntimeData() { return m_pRuntimeData.get(); }
	inline Scion::Core::ECS::Registry& GetRuntimeRegistry() { return m_RuntimeRegistry; }

	// Foldering
	SceneFolderManager& GetFolderManager() { return m_FolderManager; }
	const SceneFolderManager& GetFolderManager() const { return m_FolderManager; }

  protected:
	virtual bool LoadSceneData() override;
	virtual bool SaveSceneData( bool bOverride = false ) override;

  private:
	void OnEntityNameChanges( Scion::Editor::Events::NameChangeEvent& nameChange );
	void EnsureLegacyLayersMigrated();
	void ApplyLegacyLayerRemap( Scion::Core::ECS::Registry& registry );

  private:
	/* The runtime registry. This registry starts with the current scene's data;
	however, different scenes can be loaded via lua scripts. */
	Scion::Core::ECS::Registry m_RuntimeRegistry;

	std::unique_ptr<SceneRuntimeData> m_pRuntimeData;
	std::map<std::string, entt::entity> m_mapTagToEntity;

	SceneFolderManager m_FolderManager;

	/* Set while an old tilemap with tile colliders waits for the user's choice. */
	bool m_bUpgradePending{ false };
	size_t m_PendingColliderTiles{ 0 };

	std::unordered_set<int> m_HiddenTileLayers;
	std::vector<LegacySceneLayer> m_LegacyLayers;
	/* Old layer index to the project layer value. Only filled while the scene still has legacy layers. */
	std::unordered_map<int, int> m_LegacyLayerRemap;
};

} // namespace Scion::Editor
