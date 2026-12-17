#include "editor/displays/TileDetailsDisplay.h"

#include "editor/utilities/imgui/ImGuiUtils.h"
#include "editor/utilities/DrawComponentUtils.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"
#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"
#include "editor/tools/ToolManager.h"
#include "editor/tools/TileTool.h"
#include "editor/utilities/EditorState.h"

#include "editor/commands/CommandManager.h"

#include "Core/ECS/MainRegistry.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/Resources/AssetManager.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/CoreUtilities/ProjectInfo.h"

#include <Rendering/Essentials/Texture.h>
#include "Logger/Logger.h"

#include <imgui.h>
#include <fmt/format.h>
#include <limits>
#include <set>

using namespace Scion::Core::ECS;

namespace Scion::Editor
{
void TileDetailsDisplay::DrawSpriteComponent( Scion::Core::ECS::SpriteComponent& sprite )
{
	bool bChanged{ false };

	ImGui::SeparatorText( "Sprite" );
	ImGui::PushID( entt::type_hash<SpriteComponent>::value() );
	if ( ImGui::TreeNodeEx( "##SpriteTree", ImGuiTreeNodeFlags_DefaultOpen ) )
	{
		ImGui::AddSpaces( 2 );

		ImGui::InlineLabel( "texture: " );
		ImGui::TextColoredString( ImVec4{ 0.f, 1.f, 0.f, 1.f }, sprite.sTextureName );

		// The project owns the layer names. A value without a layer is shown as undefined.
		const auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
		const auto* pLayer = pProjectInfo->GetSpriteLayers().FindByValue( sprite.layer );
		const std::string sLayer{ pLayer ? pLayer->sLayerName : fmt::format( "Undefined ({})", sprite.layer ) };

		ImGui::InlineLabel( "layer: " );
		ImGui::TextColoredString( ImVec4{ 0.f, 1.f, 0.f, 1.f }, sLayer );

		ImGui::AddSpaces( 2 );

		// Color picker
		ImVec4 col = { sprite.color.r / 255.f, sprite.color.g / 255.f, sprite.color.b / 255.f, sprite.color.a / 255.f };
		ImGui::InlineLabel( "color" );
		if ( ImGui::ColorEdit4( "##color", &col.x, IMGUI_COLOR_PICKER_FLAGS ) )
		{
			sprite.color.r = static_cast<GLubyte>( col.x * 255.f );
			sprite.color.g = static_cast<GLubyte>( col.y * 255.f );
			sprite.color.b = static_cast<GLubyte>( col.z * 255.f );
			sprite.color.a = static_cast<GLubyte>( col.w * 255.f );
		}

		ImGui::AddSpaces( 2 );

		ImGui::PushItemWidth( 120.f );
		ImGui::InlineLabel( "width" );
		if ( ImGui::InputFloat( "##width", &sprite.width, 8.f, 8.f ) )
		{
			sprite.width = std::clamp( sprite.width, 8.f, 1366.f );
			bChanged = true;
		}

		ImGui::InlineLabel( "height" );
		if ( ImGui::InputFloat( "##height", &sprite.height, 8.f, 8.f ) )
		{
			sprite.height = std::clamp( sprite.height, 8.f, 768.f );
			bChanged = true;
		}

		ImGui::TreePop();
		ImGui::PopItemWidth();
	}

	ImGui::PopID();

	if ( bChanged )
	{
		auto pTileTool = SCENE_MANAGER().GetToolManager().GetActiveTool();
		if ( pTileTool )
		{
			// Setting the sprite rect handles the UVs as well.
			pTileTool->SetSpriteRect( glm::vec2{ sprite.width, sprite.height } );
			// We should also adjust the tileset here so when we change the width/height
			// It will show in the tileset.
		}
		else // In reality, this should never get here, should probably assert instead.
		{
			auto pTexture = MAIN_REGISTRY().GetAssetManager().GetTexture( sprite.sTextureName );
			if ( !pTexture )
				return;

			Scion::Core::GenerateUVs( sprite, pTexture->GetWidth(), pTexture->GetHeight() );
		}
	}
}

void TileDetailsDisplay::OnProjectChanged()
{
	m_ClearLayer = -1;
	m_bClearLayer = false;
}

TileDetailsDisplay::TileDetailsDisplay()
	: m_ClearLayer{ -1 }
	, m_bClearLayer{ false }
{
}

TileDetailsDisplay::~TileDetailsDisplay()
{
}

void TileDetailsDisplay::Draw()
{
	auto pCurrentScene = SCENE_MANAGER().GetCurrentSceneObject();
	auto& toolManager = SCENE_MANAGER().GetToolManager();

	auto pActiveTool = toolManager.GetActiveTool();
	if ( !pActiveTool )
		return;

	if ( !ImGui::Begin( ICON_FA_CLIPBOARD_LIST " Tile Details" ) || !pCurrentScene )
	{
		ImGui::End();
		return;
	}

	auto& tileData = pActiveTool->GetTileData();

	// Transform
	DrawComponentsUtil::DrawComponentInfo( tileData.transform );

	ImGui::AddSpaces( 2 );
	// Sprite
	DrawSpriteComponent( tileData.sprite );

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	ImGui::InlineLabel( "Box Collider" );
	ImGui::Checkbox( "##Box_Collider", &tileData.bCollider );
	if ( tileData.bCollider )
	{
		DrawComponentsUtil::DrawComponentInfo( tileData.boxCollider );
	}

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	ImGui::InlineLabel( "Circle Collider" );
	ImGui::Checkbox( "##Cicle_Collider", &tileData.bCircle );
	if ( tileData.bCircle )
	{
		DrawComponentsUtil::DrawComponentInfo( tileData.circleCollider );
	}

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	ImGui::InlineLabel( "Animation" );
	ImGui::Checkbox( "##Animation", &tileData.bAnimation );
	if ( tileData.bAnimation )
	{
		DrawComponentsUtil::DrawComponentInfo( tileData.animation );
	}

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	ImGui::InlineLabel( "Physics" );
	ImGui::Checkbox( "##Physics", &tileData.bPhysics );
	if ( tileData.bPhysics )
	{
		DrawComponentsUtil::DrawComponentInfo( tileData.physics );
	}

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	ImGui::End();

	if ( ImGui::Begin( ICON_FA_LAYER_GROUP " Tile Layers" ) )
	{
		DrawTileLayers( *pCurrentScene, tileData.sprite.layer );
	}

	ImGui::End();
}

void TileDetailsDisplay::DrawTileLayers( SceneObject& scene, int& activeLayer )
{
	const auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	const auto& projectLayers = pProjectInfo->GetSpriteLayers();

	ImGui::SeparatorText( "Tile Layers" );

	if ( ImGui::Button( ICON_FA_COG " Edit Layers..." ) )
	{
		auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>();
		pEditorState->SetDisplay( EDisplay::GameSettingsView, true );
		pEditorState->sRequestedSettingsCategory = "Layers";
	}
	ImGui::ItemToolTip( "Add, rename or delete layers in the Project Settings." );

	ImGui::AddSpaces( 2 );
	ImGui::Separator();
	ImGui::AddSpaces( 2 );

	struct LayerRow
	{
		int value{ 0 };
		std::string sName{};
		bool bDefined{ true };
	};

	std::vector<LayerRow> rows{};
	for ( const auto& layer : projectLayers.GetLayers() )
	{
		rows.push_back( LayerRow{ .value = layer.layer, .sName = layer.sLayerName } );
	}

	// Tiles can use a value that has no layer. Show it so it can still be hidden or deleted.
	std::set<int> undefinedValues{};
	int lastCheckedLayer{ std::numeric_limits<int>::min() };
	auto tileView = scene.GetRegistry().GetRegistry().view<TileComponent, SpriteComponent>();
	for ( auto entity : tileView )
	{
		const int tileLayer{ tileView.get<SpriteComponent>( entity ).layer };
		if ( tileLayer == lastCheckedLayer )
			continue;

		lastCheckedLayer = tileLayer;
		if ( !projectLayers.FindByValue( tileLayer ) )
		{
			undefinedValues.insert( tileLayer );
		}
	}

	for ( int value : undefinedValues )
	{
		rows.push_back(
			LayerRow{ .value = value, .sName = fmt::format( "Undefined ({})", value ), .bDefined = false } );
	}

	// Highest layer first, it is drawn on top.
	std::ranges::sort( rows, []( const auto& a, const auto& b ) { return a.value > b.value; } );

	if ( rows.empty() )
	{
		ImGui::TextWrapped( "There are no layers. Add some with Edit Layers." );
	}

	const float itemWidth{ ImGui::GetWindowWidth() - 96.f };

	for ( const auto& row : rows )
	{
		ImGui::PushID( row.value );

		const std::string sLabel{ row.bDefined ? fmt::format( "{} ({})", row.sName, row.value ) : row.sName };
		if ( ImGui::Selectable( sLabel.c_str(), activeLayer == row.value, 0, ImVec2{ itemWidth, 20.f } ) )
		{
			activeLayer = row.value;
		}

		const bool bHidden{ scene.IsTileLayerHidden( row.value ) };

		ImGui::SameLine();
		ImGui::PushStyleColor( ImGuiCol_Button, BLACK_TRANSPARENT );
		ImGui::PushStyleColor( ImGuiCol_ButtonActive, BLACK_TRANSPARENT );

		if ( ImGui::Button( bHidden ? ICON_FA_EYE_SLASH : ICON_FA_EYE, { 24.f, 24.f } ) )
		{
			scene.SetTileLayerHidden( row.value, !bHidden );
		}
		ImGui::ItemToolTip( "Hide or show the tiles of this layer in the editor. Game objects are never hidden." );

		ImGui::SameLine();

		if ( ImGui::Button( ICON_FA_TRASH, { 24.f, 24.f } ) )
		{
			m_bClearLayer = true;
			m_ClearLayer = row.value;
		}
		ImGui::ItemToolTip( "Delete all of the tiles on this layer in the current scene." );

		ImGui::PopStyleColor( 2 );
		ImGui::PopID();
	}

	if ( m_bClearLayer )
	{
		ImGui::OpenPopup( "Delete Tiles" );
		m_bClearLayer = false;
	}

	if ( ImGui::BeginPopupModal( "Delete Tiles", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		ImGui::TextColored( ImVec4{ 1.f, 1.f, 0.f, 1.f },
							"Are you sure?\nThis will delete all tiles on this layer in the current scene.\n"
							"Game objects are not deleted." );

		if ( ImGui::Button( "Ok" ) )
		{
			if ( !scene.ClearTileLayer( m_ClearLayer ) )
			{
				SCION_WARN( "Failed to delete the tiles on layer: [{}]", m_ClearLayer );
			}

			m_ClearLayer = -1;
			ImGui::CloseCurrentPopup();
		}

		ImGui::SameLine();

		if ( ImGui::Button( "Cancel" ) )
		{
			m_ClearLayer = -1;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}

} // namespace Scion::Editor
