#include "editor/displays/SceneHierarchyDisplay.h"
#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"
#include "editor/utilities/imgui/ImGuiUtils.h"
#include "editor/utilities/ComponentPickerUtils.h"

#include "editor/tools/ToolManager.h"
#include "editor/commands/CommandManager.h"

#include "Core/Scripting/InputManager.h"

#include "Core/ECS/MainRegistry.h"
#include "Core/ECS/Entity.h"
#include "Core/ECS/MetaUtilities.h"
#include "Core/ECS/Components/AllComponents.h"

#include "Core/Events/EventDispatcher.h"
#include "Core/Events/EngineEventTypes.h"
#include "editor/events/EditorEventTypes.h"

#include "Core/CoreUtilities/Prefab.h"
#include "Core/Resources/AssetManager.h"

#include "Windowing/Inputs/Mouse.h"
#include "Windowing/Inputs/Keyboard.h"

using namespace Scion::Windowing::Inputs;

#include <imgui.h>

using namespace Scion::Core::Events;
using namespace Scion::Core::ECS;
using namespace entt::literals;

namespace Scion::Editor
{

bool SceneHierarchyDisplay::OpenTreeNode( Scion::Core::ECS::Entity& entity )
{
	const auto& name = entity.GetName();

	ImGui::PushID( static_cast<int32_t>( entity.GetHandle() ) );

	ImGuiTreeNodeFlags nodeFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding |
								   ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

	// Get a copy of the relationships of the current entity
	auto relations = entity.GetComponent<Relationship>();
	auto curr = relations.firstChild;

	// If the selected entity is the current node, highlight the selected node
	bool bSelected{ m_pSelectedEntity && m_pSelectedEntity->GetHandle() == entity.GetHandle() };
	if ( bSelected )
		nodeFlags |= ImGuiTreeNodeFlags_Selected;

	bool bTreeNodeOpen{ false };

	// A light gets a light bulb, everything else keeps the cube
	const char* pIcon = entity.HasComponent<LightComponent>() ? ICON_FA_LIGHTBULB : ICON_FA_CUBE;
	bTreeNodeOpen = ImGui::TreeNodeEx( fmt::format( "{} {}", pIcon, name ).c_str(), nodeFlags );
	auto pCurrentScene = SCENE_MANAGER().GetCurrentScene();

	if ( ImGui::IsItemClicked() )
	{
		m_pSelectedEntity = std::make_shared<Entity>( pCurrentScene->GetRegistryPtr(), entity.GetHandle() );
		TOOL_MANAGER().SetSelectedEntity( entity.GetHandle() );
	}

	ImGui::PopID();

	if ( ImGui::BeginDragDropSource() )
	{
		ImGui::SetDragDropPayload( "SceneHierarchy", &( entity.GetHandle() ), sizeof( entity.GetHandle() ) );
		ImGui::TextString( entity.GetName() );
		ImGui::EndDragDropSource();
	}

	if ( ImGui::BeginDragDropTarget() )
	{
		const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SceneHierarchy" );

		if ( payload )
		{
			SCION_ASSERT( payload->DataSize == sizeof( entity.GetHandle() ) );
			entt::entity* ent = (entt::entity*)payload->Data;
			entity.AddChild( *ent );
		}

		ImGui::EndDragDropTarget();
	}

	while ( curr != entt::null && bTreeNodeOpen )
	{
		Entity ent{ pCurrentScene->GetRegistryPtr(), curr };
		if ( OpenTreeNode( ent ) )
			ImGui::TreePop();

		curr = ent.GetComponent<Relationship>().nextSibling;
	}

	return bTreeNodeOpen;
}

void SceneHierarchyDisplay::AddComponent( Scion::Core::ECS::Entity& entity, bool* bAddComponent )
{
	if ( !bAddComponent )
		return;

	if ( *bAddComponent )
		ImGui::OpenPopup( "Add Component" );

	if ( ImGui::BeginPopupModal( "Add Component", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		auto& registry = entity.GetEnttRegistry();

		static std::string sSearchBuf{};
		static std::string sSelectedName{};
		static entt::id_type selectedId{ 0 };
		static bool bError{ false };

		if ( !m_ComponentList.has_value() )
			m_ComponentList = BuildComponentList();

		entt::id_type chosen =
			DrawComponentPicker( "##add_component_combo", *m_ComponentList, sSearchBuf, sSelectedName );
		if ( chosen != 0 )
		{
			for ( const auto& entry : *m_ComponentList )
			{
				if ( entry.typeId == chosen )
				{
					sSelectedName = entry.sDisplayName;
					break;
				}
			}
			selectedId = chosen;
			bError = false;
		}

		if ( bError )
		{
			ImGui::TextColoredFormatted( ImVec4{ 1.f, 0.f, 0.f, 1.f },
										 "Game Object already has [{}] - Please make another selection.",
										 sSelectedName );
		}

		if ( ImGui::Button( "Ok" ) && !bError )
		{
			if ( !sSelectedName.empty() )
			{
				for ( auto&& [ id, storage ] : registry.storage() )
				{
					if ( id != selectedId )
						continue;

					if ( storage.contains( entity.GetHandle() ) )
					{
						bError = true;
						SCION_ERROR( "Entity already has component [{}]", sSelectedName );
						break;
					}

					// The entity does not have that component yet, proceed.
					break;
				}
			}

			if ( !bError && selectedId != 0 )
			{
				auto&& storage = registry.storage( selectedId );
				if ( !storage )
				{
					const auto addComponent =
						Scion::Core::Utils::InvokeMetaFunction( selectedId, "add_component_default"_hs, entity );

					if ( addComponent )
					{
						EVENT_DISPATCHER().EmitEvent( Events::AddComponentEvent{
							.pEntity = &entity, .eType = Events::GetComponentTypeFromStr( sSelectedName ) } );

						*bAddComponent = false;

						ImGui::CloseCurrentPopup();
					}
					else
					{
						// This should probably fail/throw
						SCION_ASSERT( addComponent && "Failed to add component." );
						*bAddComponent = false;
						bError = true;
						ImGui::CloseCurrentPopup();
					}
				}
				else
				{
					storage->push( entity.GetHandle() );

					EVENT_DISPATCHER().EmitEvent( Events::AddComponentEvent{
						.pEntity = &entity, .eType = Events::GetComponentTypeFromStr( sSelectedName ) } );

					*bAddComponent = false;
					sSelectedName.clear();
					selectedId = 0;
					ImGui::CloseCurrentPopup();
				}
			}
		}

		ImGui::SameLine();
		if ( ImGui::Button( "Cancel" ) )
		{
			bError = false;
			sSelectedName.clear();
			selectedId = 0;
			sSearchBuf.clear();
			*bAddComponent = false;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}

void SceneHierarchyDisplay::DrawGameObjectDetails()
{
	if ( !ImGui::Begin( ICON_FA_LIST " Object Details" ) )
	{
		ImGui::End();
		return;
	}

	if ( ImGui::BeginPopupContextWindow() )
	{
		if ( ImGui::Selectable( "Add Component" ) )
			m_bAddComponent = true;

		ImGui::EndPopup();
	}

	if ( m_pSelectedEntity && m_bAddComponent )
	{
		AddComponent( *m_pSelectedEntity, &m_bAddComponent );
	}

	if ( m_pSelectedEntity )
	{
		if ( !m_pSelectedEntity->HasComponent<UneditableComponent>() )
		{
			DrawEntityComponents();
		}
		else
		{
			DrawUneditableTypes();
		}
	}

	ImGui::End();
}

void SceneHierarchyDisplay::DrawUneditableTypes()
{
	if ( !m_pSelectedEntity )
		return;

	if ( auto* pUnedit = m_pSelectedEntity->TryGetComponent<UneditableComponent>() )
	{
		if ( pUnedit->eType == EUneditableType::PlayerStart )
		{
			DrawPlayerStart();
		}
	}
}

void SceneHierarchyDisplay::DrawPlayerStart()
{
	ImGui::SeparatorText( "Player Start" );
	ImGui::InlineLabel( ICON_FA_FLAG ICON_FA_GAMEPAD " Player Start Character: " );
	if ( auto pCurrentScene = SCENE_MANAGER().GetCurrentScene() )
	{
		std::string sPlayerStartCharacter{ pCurrentScene->GetPlayerStart().GetCharacterName() };
		ImGui::SetCursorPosX( 225.f );
		ImGui::TextColoredString( ImVec4{ 0.7f, 0.7f, 0.7f, 1.f }, sPlayerStartCharacter );
	}
}

void SceneHierarchyDisplay::DrawEntityComponents()
{
	auto& registry = m_pSelectedEntity->GetEnttRegistry();

	for ( const auto&& [ id, storage ] : registry.storage() )
	{
		if ( !storage.contains( m_pSelectedEntity->GetHandle() ) )
			continue;

		// Do not draw tile or relationship components
		if ( id == entt::type_hash<TileComponent>::value() || id == entt::type_hash<Relationship>::value() )
			continue;

		const auto drawInfo =
			Scion::Core::Utils::InvokeMetaFunction( id, "DrawEntityComponentInfo"_hs, *m_pSelectedEntity );

		if ( drawInfo )
		{
			ImGui::Spacing();
			ImGui::PushID( id );
			if ( ImGui::Button( "remove" ) )
			{
				storage.remove( m_pSelectedEntity->GetHandle() );
			}
			ImGui::PopID();
		}

		ImGui::Spacing();
		ImGui::Separator();
	}
}

bool SceneHierarchyDisplay::DeleteSelectedEntity()
{
	SCION_ASSERT( m_pSelectedEntity && "Selected Entity must be valid if trying to delete!" );

	if ( auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject() )
	{
		if ( m_pSelectedEntity->HasComponent<UneditableComponent>() )
		{
			SCION_ERROR( "Failed to delete selected entity. - Selected entity is uneditable." );
			return false;
		}

		if ( !pCurrentScene->DeleteGameObjectById( m_pSelectedEntity->GetHandle() ) )
		{
			SCION_ERROR( "Failed to delete selected entity." );
			return false;
		}

		m_pSelectedEntity = nullptr;
		SCENE_MANAGER().GetToolManager().SetSelectedEntity( entt::null );
	}
	else
	{
		SCION_ERROR( "Trying to delete an entity with no active scene." );
		return false;
	}

	return true;
}

bool SceneHierarchyDisplay::DuplicateSelectedEntity()
{
	SCION_ASSERT( m_pSelectedEntity && "Selected Entity must be valid if trying to duplicate!" );

	if ( auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject() )
	{
		if ( !pCurrentScene->DuplicateGameObject( m_pSelectedEntity->GetHandle() ) )
		{
			SCION_ERROR( "Failed to duplicate selected entity." );
			return false;
		}
	}
	else
	{
		SCION_ERROR( "Trying to duplicate an entity with no active scene." );
		return false;
	}

	return true;
}

void SceneHierarchyDisplay::OnEntityChanged( Scion::Editor::Events::SwitchEntityEvent& swEntEvent )
{
	if ( !swEntEvent.pEntity )
	{
		SCION_ERROR( "Failed to change entity. Entity was invalid." );
		return;
	}
	auto pCurrentScene = SCENE_MANAGER().GetCurrentScene();
	if ( !pCurrentScene )
	{
		SCION_ERROR( "Failed to change entity. Current scene was invalid." );
		return;
	}

	// Ensure that the entity is valid
	if ( !pCurrentScene->GetRegistry().IsValid( swEntEvent.pEntity->GetHandle() ) )
	{
		SCION_ERROR( "Failed to change entity. Entity was invaild." );
		return;
	}

	m_pSelectedEntity =
		std::make_shared<Scion::Core::ECS::Entity>( pCurrentScene->GetRegistryPtr(), swEntEvent.pEntity->GetHandle() );

	SCION_ASSERT( m_pSelectedEntity && "Entity must be valid here!" );
}

void SceneHierarchyDisplay::OnKeyPressed( Scion::Core::Events::KeyEvent& keyEvent )
{
	if ( !m_bWindowActive || keyEvent.eType == EKeyEventType::Released )
		return;

	if ( m_pSelectedEntity )
	{
		auto& keyboard = INPUT_MANAGER().GetKeyboard();
		if ( keyboard.IsKeyPressed( SCION_KEY_RCTRL ) || keyboard.IsKeyPressed( SCION_KEY_LCTRL ) )
		{
			if ( keyEvent.key == SCION_KEY_D )
			{
				DuplicateSelectedEntity();
			}
		}
		else
		{
			if ( keyEvent.key == SCION_KEY_DELETE )
			{
				DeleteSelectedEntity();
			}
		}
	}
}

void SceneHierarchyDisplay::OnAddComponent( Scion::Editor::Events::AddComponentEvent& addCompEvent )
{
	if ( addCompEvent.pEntity && addCompEvent.eType == Events::EComponentType::Text )
	{
		if ( !addCompEvent.pEntity->HasComponent<UIComponent>() )
		{
			addCompEvent.pEntity->AddComponent<UIComponent>();
		}
	}
}

void SceneHierarchyDisplay::DrawFolder( SceneFolder& folder, SceneObject* pCurrentScene )
{
	bool bRenamingFolder{ false };
	auto& folderManager = pCurrentScene->GetFolderManager();

	if ( m_RenamingFolderId == folder.id )
	{
		DrawFolderRenameInline( folderManager, folder );
		bRenamingFolder = true;
	}

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding |
							   ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;

	ImGui::PushID( static_cast<int>( folder.id ) );

	if ( !bRenamingFolder )
	{
		const bool bHasChildren = !folder.entityNames.empty() || !folderManager.GetChildFolders( folder.id ).empty();

		if ( !bHasChildren )
			flags |= ImGuiTreeNodeFlags_Leaf;

		// If the folder selected is the current node, highlight the selected node
		bool bSelected{ m_SelectedEntityFolderId && *m_SelectedEntityFolderId == folder.id };
		if ( bSelected )
		{
			flags |= ImGuiTreeNodeFlags_Selected;
		}

		if ( folder.bPendingOpen )
		{
			ImGui::SetNextItemOpen( true, ImGuiCond_Always );
			folder.bPendingOpen = false;
		}
		else
		{
			ImGui::SetNextItemOpen( folder.bExpanded, ImGuiCond_Once );
		}

		const std::string nodeLabel = fmt::format( "##folder_{}", folder.id );
		const ImGuiID nodeId = ImGui::GetID( nodeLabel.c_str() );
		const bool bIsOpen = ImGui::GetStateStorage()->GetInt( nodeId ) != 0;
		const char* icon = bIsOpen ? ICON_FA_FOLDER_OPEN : ICON_FA_FOLDER;

		ImGui::PushStyleColor( ImGuiCol_Text, ImVec4{ 1.f, 0.85f, 0.3f, 1.0f } );
		folder.bExpanded = ImGui::TreeNodeEx( nodeLabel.c_str(), flags, "%s %s", icon, folder.sName.c_str() );
		ImGui::PopStyleColor();
	}

	auto& editorReg = pCurrentScene->GetRegistry();

	if ( ImGui::IsItemClicked() )
	{
		m_pSelectedEntity.reset();
		m_SelectedEntityFolderId = folder.id;
	}

	if ( !bRenamingFolder && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) )
	{
		m_RenamingFolderId = folder.id;
		std::strncpy( m_RenameBuffer, folder.sName.c_str(), sizeof( m_RenameBuffer ) - 1 );
	}

	// ----------------------------------------------------------------------
	// Drag source - Folders can be dragged to reparent
	// ----------------------------------------------------------------------
	if ( !bRenamingFolder && ImGui::BeginDragDropSource() )
	{
		ImGui::SetDragDropPayload( "SceneFolder", &folder.id, sizeof( folder.id ) );
		ImGui::TextString( folder.sName );
		ImGui::EndDragDropSource();
	}

	// ----------------------------------------------------------------------
	// Drag target - accepts entities and other folders
	// ----------------------------------------------------------------------
	if ( !bRenamingFolder && ImGui::BeginDragDropTarget() )
	{
		// Entity dropped onto folder
		if ( const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SceneHierarchy" ) )
		{
			SCION_ASSERT( payload->DataSize == sizeof( entt::entity ) );
			entt::entity dropped = *static_cast<const entt::entity*>( payload->Data );
			if ( editorReg.IsValid( dropped ) )
			{
				Entity droppedEnt{ &editorReg, dropped };
				const auto& id = droppedEnt.GetComponent<Identification>();
				folderManager.MoveEntityToFolder( id.name, folder.id );

				// Force folder open so the new member is immediately visible
				folder.bPendingOpen = true;
			}
		}

		// Folder dropped onto folder - reparent
		if ( const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SceneFolder" ) )
		{
			SCION_ASSERT( payload->DataSize == sizeof( SceneFolder::Id ) );
			SceneFolder::Id draggedId = *static_cast<const SceneFolder::Id*>( payload->Data );
			folderManager.MoveFolderToParent( draggedId, folder.id );

			if ( auto* pParentFolder = folderManager.GetFolder( draggedId ) )
				pParentFolder->bPendingOpen = true;

			// Force folder open so the moved child folder is immediately visible
			folder.bPendingOpen = true;
		}

		ImGui::EndDragDropTarget();
	}

	OpenFolderContext( folder, pCurrentScene );

	if ( folder.bExpanded )
	{
		// -- Child folders first (recursion)
		for ( auto* pChild : folderManager.GetChildFolders( folder.id ) )
		{
			DrawFolder( *pChild, pCurrentScene );
		}

		// -- Member entities
		for ( const auto& entityName : folder.entityNames )
		{
			// Resolve name -> handle via tag map each frame
			auto optEnt = editorReg.GetRegistry().view<Identification>() | std::views::filter( [ & ]( entt::entity e ) {
							  return editorReg.GetRegistry().get<Identification>( e ).name == entityName;
						  } );

			for ( auto entity : optEnt )
			{
				if ( !editorReg.IsValid( entity ) )
					continue;

				Entity ent{ &editorReg, entity };
				if ( !m_TextFilter.PassFilter( ent.GetName().c_str() ) )
					continue;

				const auto& rel = ent.GetComponent<Relationship>();
				if ( rel.parent != entt::null )
					continue; // Only root members

				if ( OpenTreeNode( ent ) )
					ImGui::TreePop();
			}
		}

		// If we are renaming the folder, it is not currently a node, it is an input text widget
		if ( !bRenamingFolder )
			ImGui::TreePop();
	}

	ImGui::PopID();
}

void SceneHierarchyDisplay::DrawFolderRenameInline( SceneFolderManager& folderManager, SceneFolder& folder )
{
	ImGui::SetNextItemWidth( -1.f );
	std::string renameCheck{ m_RenameBuffer };

	bool bFolderExists = folderManager.FolderExists( renameCheck );

	ImGui::SetKeyboardFocusHere();
	if ( ImGui::InputText( "##folderRename",
						   m_RenameBuffer,
						   sizeof( m_RenameBuffer ),
						   ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll ) )
	{
		if ( !bFolderExists )
		{
			if ( m_RenameBuffer[ 0 ] != '\0' )
			{
				folder.sName = m_RenameBuffer;
			}

			m_RenamingFolderId = 0;
		}
	}

	if ( bFolderExists )
	{
		ImGui::TextColored( ImVec4{ 1.f, 0.f, 0.f, 1.f }, "Folder [%s] already exists.", renameCheck.c_str() );
	}

	// Check to see if the user has clicked away, if so, cancel
	if ( !ImGui::IsItemActive() && !ImGui::IsItemHovered() && ImGui::IsMouseClicked( 0 ) )
		m_RenamingFolderId = 0;
}

void SceneHierarchyDisplay::OpenFolderContext( SceneFolder& folder, SceneObject* pCurrentScene )
{
	const std::string popupId = fmt::format( "##FolderCtx_{}", folder.id );

	if ( ImGui::BeginPopupContextItem( popupId.c_str() ) )
	{
		if ( ImGui::Selectable( "Rename" ) )
		{
			m_RenamingFolderId = folder.id;
			std::strncpy( m_RenameBuffer, folder.sName.c_str(), sizeof( m_RenameBuffer ) - 1 );
		}

		if ( m_pSelectedEntity )
		{
			const bool bAlreadyIn = folder.ContainsByName( m_pSelectedEntity->GetName() );

			if ( !bAlreadyIn && ImGui::Selectable( "Move Selected Entity Here" ) )
			{
				pCurrentScene->GetFolderManager().MoveEntityToFolder( m_pSelectedEntity->GetName(), folder.id );
			}

			if ( bAlreadyIn && ImGui::Selectable( "Remove Selected Entity from Folder" ) )
			{
				pCurrentScene->GetFolderManager().MoveEntityToFolder( m_pSelectedEntity->GetName(), 0 );
			}
		}

		ImGui::Separator();

		if ( ImGui::Selectable( "Delete Folder" ) )
		{
			// Entities are NOT deleted — they just become unfoldered
			m_FolderToDeleteId = folder.id;
			ImGui::EndPopup();
			return;
		}

		ImGui::EndPopup();
	}
}

void SceneHierarchyDisplay::DeleteSelectedFolder()
{
	if ( m_FolderToDeleteId.has_value() )
	{
		if ( auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject() )
		{
			pCurrentScene->GetFolderManager().DeleteFolder( *m_FolderToDeleteId );
			m_FolderToDeleteId.reset();
		}
	}
}

void SceneHierarchyDisplay::OpenContext( SceneObject* pCurrentScene )
{
	if ( !pCurrentScene )
		return;

	if ( m_pSelectedEntity )
	{
		if ( ImGui::BeginPopupContextWindow() )
		{
			// Uneditable entities cannot be made into prefabs
			if ( !m_pSelectedEntity->HasComponent<UneditableComponent>() )
			{
				if ( ImGui::Selectable( "Create Prefab" ) )
				{
					auto newPrefab = Scion::Core::PrefabCreator::CreatePrefab( Scion::Core::EPrefabType::Character,
																			   *m_pSelectedEntity );
					ASSET_MANAGER().AddPrefab( m_pSelectedEntity->GetName() + "_pfab", std::move( newPrefab ) );
				}
			}

			if ( ImGui::Selectable( "Delete" ) )
			{
				if ( !DeleteSelectedEntity() )
				{
					SCION_ERROR( "Failed to delete the selected entity." );
				}
			}

			if ( ImGui::Selectable( "Duplicate" ) )
			{
				if ( !DuplicateSelectedEntity() )
				{
					SCION_ERROR( "Failed to duplicated the selected entity." );
				}
			}

			ImGui::EndPopup();
		}
	}
	else
	{
		if ( ImGui::BeginPopupContextWindow( "##SceneHierarchyContext" ) )
		{
			if ( ImGui::Selectable( "Add New Folder" ) )
			{
				pCurrentScene->GetFolderManager().CreateFolder( "New Folder" );
			}

			if ( ImGui::Selectable( "Add New Game Object" ) )
			{
				if ( !pCurrentScene->AddGameObject() )
				{
					SCION_ERROR( "Failed to add new game object to scene [{}]", pCurrentScene->GetName() );
				}
			}

			ImGui::EndPopup();
		}
	}

	if ( m_bWindowActive && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() &&
		 ( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) || ImGui::IsMouseClicked( ImGuiMouseButton_Right ) ) )
	{
		m_pSelectedEntity = nullptr;
	}
}

SceneHierarchyDisplay::SceneHierarchyDisplay()
{
	ADD_SWE_HANDLER( Events::SwitchEntityEvent, &SceneHierarchyDisplay::OnEntityChanged, *this );
	ADD_EVENT_HANDLER( KeyEvent, &SceneHierarchyDisplay::OnKeyPressed, *this );
	ADD_EVENT_HANDLER( Events::AddComponentEvent, &SceneHierarchyDisplay::OnAddComponent, *this )
}

SceneHierarchyDisplay::~SceneHierarchyDisplay() = default;

void SceneHierarchyDisplay::OnProjectClosing()
{
	// The selection points into the registry of a scene that is about to be destroyed
	m_pSelectedEntity = nullptr;
	m_SelectedEntityFolderId.reset();
	m_FolderToDeleteId.reset();
	m_RenamingFolderId = 0;
	m_bAddComponent = false;
}

void SceneHierarchyDisplay::Update()
{
	DeleteSelectedFolder();
}

void SceneHierarchyDisplay::Draw()
{
	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();
	if ( !ImGui::Begin( ICON_FA_SITEMAP " Scene Hierarchy###SceneHierarchyDisplay" ) || !pCurrentScene )
	{
		ImGui::End();
		return;
	}

	m_bWindowActive = ImGui::IsWindowFocused();

	OpenContext( pCurrentScene );

	ImGui::Separator();
	ImGui::AddSpaces( 1 );
	ImGui::InlineLabel( ICON_FA_SEARCH, 32.f );
	m_TextFilter.Draw( "##search_filter" );
	ImGui::AddSpaces( 1 );
	ImGui::Separator();

	auto& folderManager = pCurrentScene->GetFolderManager();
	auto& editorReg = pCurrentScene->GetRegistry();

	// Collect all entity handles that belong to at least one folder
	std::unordered_set<entt::entity> folderedEntities{};

	for ( const auto& [ _, folder ] : folderManager.GetFolders() )
	{
		for ( const auto& sName : folder.entityNames )
		{
			if ( auto* pEntity = pCurrentScene->GetHandleByTag( sName ) )
			{
				folderedEntities.insert( *pEntity );
			}
		}
	}

	// Draw the folders -- Only draw the root-level folders, children are drawn recursively
	for ( auto& [ _, folder ] : folderManager.GetFolders() )
	{
		if ( folder.parentId != SceneFolder::NoParent )
			continue;

		DrawFolder( folder, pCurrentScene );
	}

	auto& registry = pCurrentScene->GetRegistry();
	auto sceneEntities = registry.GetRegistry().view<entt::entity>( entt::exclude<TileComponent, ScriptComponent> );

	for ( auto entity : sceneEntities )
	{
		// We need to skip the entities that are in folders
		if ( folderedEntities.contains( entity ) )
			continue;

		Entity ent{ &registry, entity };
		if ( !m_TextFilter.PassFilter( ent.GetName().c_str() ) )
			continue;

		// Do not redraw the children
		const auto& relations = ent.GetComponent<Relationship>();
		if ( relations.parent == entt::null )
		{
			if ( OpenTreeNode( ent ) )
			{
				ImGui::TreePop();
			}
		}
	}

	ImVec2 avail = ImGui::GetContentRegionAvail();
	if ( avail.y < 24.f )
		avail.y = 24.f;

	ImGui::InvisibleButton( "##HierarchyRootDropZone", avail );
	if ( ImGui::BeginDragDropTarget() )
	{
		if ( const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SceneHierarchy" ) )
		{
			SCION_ASSERT( payload->DataSize == sizeof( entt::entity ) );
			entt::entity dropped = *static_cast<const entt::entity*>( payload->Data );
			if ( editorReg.IsValid( dropped ) )
			{
				Entity droppedEnt{ &editorReg, dropped };
				const auto& id = droppedEnt.GetComponent<Identification>();
				folderManager.MoveEntityToFolder( id.name, SceneFolder::NullId );
			}
		}

		if ( const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SceneFolder" ) )
		{
			SCION_ASSERT( payload->DataSize == sizeof( SceneFolder::Id ) );
			SceneFolder::Id draggedId = *static_cast<const SceneFolder::Id*>( payload->Data );
			folderManager.MoveFolderToParent( draggedId, SceneFolder::NoParent );
		}

		ImGui::EndDragDropTarget();
	}

	ImGui::End();

	DrawGameObjectDetails();
}
} // namespace Scion::Editor
