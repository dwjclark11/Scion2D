#pragma once
#include <sol/sol.hpp>
#include "Core/Scene/SceneManager.h"

#define SCENE_MANAGER() Scion::Editor::EditorSceneManager::GetInstance()
#define COMMAND_MANAGER() SCENE_MANAGER().GetCommandManager()
#define TOOL_MANAGER() SCENE_MANAGER().GetToolManager()

namespace Scion::Core
{
enum class EMapType;
namespace Events
{
class EventDispatcher;
}
} // namespace Scion::Core

namespace Scion::Editor
{
class ToolManager;
class SceneObject;
class CommandManager;

class EditorSceneManager : public Scion::Core::SceneManager
{
  public:
	static EditorSceneManager& GetInstance();
	virtual ~EditorSceneManager();

	virtual bool AddScene( const std::string& sSceneName, Scion::Core::EMapType eType ) override;
	bool AddSceneObject( const std::string& sSceneName, const std::string& sSceneData );
	bool DeleteScene( const std::string& sSceneName );

	ToolManager& GetToolManager();
	CommandManager& GetCommandManager();
	Scion::Core::Events::EventDispatcher& GetDispatcher();

	void SetTileset( const std::string& sTileset );

	SceneObject* GetCurrentSceneObject();

	bool SaveAllScenes();

	/**
	 * @brief Removes all scenes from the scene manager and resets the tools and undo history.
	 *
	 * Scenes are not saved and no files are touched on disk. Save everything before calling this.
	 */
	void ClearProject();

	bool CheckTagName( const std::string& sTagName );

	void UpdateScenes();

	std::string GetSceneFilepath( const std::string& sSceneName );

	inline const std::map<std::string, std::shared_ptr<Scion::Core::Scene>>& GetAllScenes() const
	{
		return m_mapScenes;
	}

	inline const std::string& GetCurrentTileset() const { return m_sCurrentTileset; }

	static void CreateSceneManagerLuaBind( sol::state& lua );

  private:
	std::unique_ptr<ToolManager> m_pToolManager;
	std::unique_ptr<CommandManager> m_pCommandManager;
	std::unique_ptr<Scion::Core::Events::EventDispatcher> m_pSceneDispatcher;

  private:
	EditorSceneManager();
	EditorSceneManager( const EditorSceneManager& ) = delete;
	EditorSceneManager& operator=( const EditorSceneManager& ) = delete;
};
} // namespace Scion::Editor

#define ADD_SWE_HANDLER( Event, Func, Handler )                                                                        \
	{                                                                                                                  \
		for ( auto& pDispatcher : TOOL_MANAGER().GetDispatchers() )                                                    \
		{                                                                                                              \
			if ( !pDispatcher )                                                                                        \
				continue;                                                                                              \
			pDispatcher->AddHandler<Event, Func>( Handler );                                                           \
		}                                                                                                              \
	}
