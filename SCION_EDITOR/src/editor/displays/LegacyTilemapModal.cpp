#include "editor/displays/LegacyTilemapModal.h"
#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"

#include "Core/Loaders/TilemapLoader.h"
#include "Logger/Logger.h"

#include <imgui.h>
#include <cfloat>

namespace
{
constexpr const char* POPUP_NAME{ "Convert tile colliders?##LegacyTilemap" };
constexpr float MODAL_MIN_WIDTH{ 520.f };
} // namespace

namespace Scion::Editor
{

void LegacyTilemapModal::Draw()
{
	auto* pScene = SCENE_MANAGER().GetCurrentSceneObject();
	if ( !pScene || !pScene->IsTilemapUpgradePending() )
		return;

	if ( !ImGui::IsPopupOpen( POPUP_NAME ) )
	{
		ImGui::OpenPopup( POPUP_NAME );
	}

	ImGui::SetNextWindowPos( ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2{ 0.5f, 0.5f } );
	ImGui::SetNextWindowSizeConstraints( ImVec2{ MODAL_MIN_WIDTH, 0.f }, ImVec2{ FLT_MAX, FLT_MAX } );

	bool bOpen{ true };
	const bool bShown = ImGui::BeginPopupModal( POPUP_NAME, &bOpen, ImGuiWindowFlags_AlwaysAutoResize );

	// Closing the window with the X is the same as Cancel.
	if ( !bOpen )
	{
		if ( bShown )
		{
			ImGui::EndPopup();
		}

		pScene->CancelLegacyTilemapUpgrade();
		return;
	}

	if ( !bShown )
		return;

	ImGui::TextWrapped( "%s has %zu tiles with colliders or physics. Tiles no longer support them.",
						pScene->GetSceneName().c_str(),
						pScene->GetPendingColliderTileCount() );
	ImGui::Spacing();

	if ( ImGui::Button( "Convert" ) )
	{
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();

		if ( !pScene->UpgradeLegacyTilemap( ELegacyColliderChoice::Convert ) )
		{
			SCION_ERROR( "The upgrade of scene [{}] failed. See the log above.", pScene->GetSceneName() );
		}

		return;
	}

	ImGui::SameLine();

	if ( ImGui::Button( "Drop" ) )
	{
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();

		if ( !pScene->UpgradeLegacyTilemap( ELegacyColliderChoice::Drop ) )
		{
			SCION_ERROR( "The upgrade of scene [{}] failed. See the log above.", pScene->GetSceneName() );
		}

		return;
	}

	ImGui::SameLine();

	if ( ImGui::Button( "Cancel" ) )
	{
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		pScene->CancelLegacyTilemapUpgrade();
		return;
	}

	ImGui::Spacing();
	ImGui::PushStyleColor( ImGuiCol_Text, ImVec4{ 0.6f, 0.6f, 0.6f, 1.f } );
	ImGui::TextWrapped( "Convert: creates one collider game object per tile at the same position, in the group %s. "
						"Drop: removes the colliders and physics and keeps the tiles. "
						"The old file is kept as .bak either way.",
						Scion::Core::Loaders::LEGACY_TILE_COLLIDER_GROUP );
	ImGui::PopStyleColor();

	ImGui::EndPopup();
}

} // namespace Scion::Editor



