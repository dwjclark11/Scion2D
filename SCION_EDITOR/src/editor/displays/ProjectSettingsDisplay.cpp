#include "editor/displays/ProjectSettingsDisplay.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/CoreUtilities/ProjectInfo.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Events/EventDispatcher.h"
#include "Physics/PhysicsUtilities.h"
#include "ScionFilesystem/Dialogs/FileDialog.h"
#include "Rendering/Essentials/Texture.h"
#include "Logger/Logger.h"

#include "editor/utilities/imgui/ImGuiUtils.h"
#include "editor/utilities/EditorState.h"
#include "editor/events/EditorEventTypes.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"
#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>

using namespace Scion::Physics;
using namespace Scion::Filesystem;

namespace Scion::Editor
{
ProjectSettingsDisplay::ProjectSettingsDisplay()
	: m_SettingsCategory{}
	, m_sSelectedCategory{ "General" }
{
	CreateProjectSettings();
}

ProjectSettingsDisplay::~ProjectSettingsDisplay() = default;

void ProjectSettingsDisplay::Update()
{
}

void ProjectSettingsDisplay::OnProjectChanged()
{
	m_bIconPathError = false;
	m_sSelectedCategory = "General";

	m_sNewLayerName.clear();
	m_NewLayerValue = -1;
	m_sLayerError.clear();
	m_sRenameLayerBuf.clear();
	m_RenamingLayer = -1;
	m_bFocusRename = false;
	m_PendingDeleteLayer = -1;
	m_bOpenDeletePopup = false;
}
void ProjectSettingsDisplay::Draw()
{
	if ( auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>() )
	{
		if ( !pEditorState->IsDisplayOpen( EDisplay::GameSettingsView ) )
		{
			return;
		}
	}

	ImGui::Begin( ICON_FA_COG " Project Settings###ProjectSettingsDisplay" );

	// Other displays can ask for a category to be shown, for example the Tile Layers window.
	if ( auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>();
		 pEditorState && !pEditorState->sRequestedSettingsCategory.empty() )
	{
		m_sSelectedCategory = pEditorState->sRequestedSettingsCategory;
		pEditorState->sRequestedSettingsCategory.clear();
		ImGui::SetWindowFocus();
	}

	const float leftWidth = 250.0f;

	ImGui::Columns( 2, nullptr, true );
	ImGui::SetColumnWidth( 0, leftWidth );

	// Create two child regions side-by-side
	ImGui::BeginChild( "SettingsNav", ImVec2( leftWidth, 0 ), true ); // Left: category tree
	DrawCategoryTree( m_SettingsCategory, m_sSelectedCategory );
	ImGui::EndChild();

	ImGui::NextColumn();

	ImGui::BeginChild( "SettingsPanel", ImGui::GetContentRegionAvail(), true ); // Right: settings panel
	DrawSettingsPanel( m_SettingsCategory, m_sSelectedCategory );
	ImGui::EndChild();

	ImGui::Columns( 1 );

	ImGui::End();
}

void ProjectSettingsDisplay::DrawCategoryTree( const SettingCategory& category, std::string& selected )
{
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow;

	if ( !category.subCategories.empty() )
	{
		bool bOpen = ImGui::TreeNodeEx( category.sName.c_str(), flags );
		if ( ImGui::IsItemClicked() )
		{
			selected = category.sName;
		}

		if ( bOpen )
		{
			for ( const auto& sub : category.subCategories )
			{
				DrawCategoryTree( sub, selected );
			}
			ImGui::TreePop();
		}
	}
	else
	{
		if ( ImGui::Selectable( category.sName.c_str(), selected == category.sName ) )
		{
			selected = category.sName;
		}
	}
}
void ProjectSettingsDisplay::DrawSettingsPanel( const SettingCategory& category, std::string& selected )
{
	if ( category.sName == selected )
	{
		for ( const auto& item : category.items )
		{
			item.drawFunc();
			ImGui::Separator();
		}
	}

	for ( const auto& sub : category.subCategories )
	{
		DrawSettingsPanel( sub, selected );
	}
}

void ProjectSettingsDisplay::CreateProjectSettings()
{
	auto& coreGlobals = CORE_GLOBALS();
	auto& mainRegistry = MAIN_REGISTRY();
	auto& pProjectInfo = mainRegistry.GetContext<Scion::Core::ProjectInfoPtr>();
	SCION_ASSERT( pProjectInfo && "Project Info was not setup correctly." );

	SettingCategory projectSettings{ .sName = "Project" };
	projectSettings.subCategories.emplace_back( CreateGeneralSettings( coreGlobals, *pProjectInfo, mainRegistry ) );
	projectSettings.subCategories.emplace_back( CreatePhysicsSettings( coreGlobals, *pProjectInfo, mainRegistry ) );
	projectSettings.subCategories.emplace_back( CreateGraphicsSettings( coreGlobals, *pProjectInfo, mainRegistry ) );
	projectSettings.subCategories.emplace_back( CreateAudioSettings( coreGlobals, *pProjectInfo, mainRegistry ) );
	projectSettings.subCategories.emplace_back( CreateLayerSettings( *pProjectInfo ) );

	m_SettingsCategory = projectSettings;
}

// clang-format off
ProjectSettingsDisplay::SettingCategory ProjectSettingsDisplay::CreateGeneralSettings(
	Scion::Core::CoreEngineData& coreGlobals, Scion::Core::ProjectInfo& projectInfo,
	Scion::Core::ECS::MainRegistry& mainRegistry )
{
	return SettingCategory{
		.sName = "General",
		.items = {
			{ "Project Name",
				[ & ]() {
					std::string sGameName = projectInfo.GetProjectName();
					ImGui::InlineLabel( "Project Name" );
					if ( ImGui::InputText( "##project_name", &sGameName ) )
					{
						projectInfo.SetProjectName( sGameName );
					}
				}
			},
			{ "Version",
				[ & ]() {
					std::string sVersion{ projectInfo.GetProjectVersion() };
					ImGui::InlineLabel( "Version" );
					if ( ImGui::InputText( "##version", &sVersion ) )
					{
						projectInfo.SetProjectVersion( sVersion );
					}
				}
			},
			{ "Copyright Notice",
				[ & ]() {
					std::string sCopyright{ projectInfo.GetCopyRightNotice() };
					ImGui::InlineLabel( "Copyright Notice" );
					if ( ImGui::InputText( "##copyright_notice", &sCopyright ) )
					{
						projectInfo.SetCopyRightNotice( sCopyright );
					}
				}
			},
			{ "Description",
				[ & ]() {
					std::string sDescription{ projectInfo.GetProjectDescription() };
					ImGui::InlineLabel( "Description" );
					if ( ImGui::InputText( "##description", &sDescription ) )
					{
						projectInfo.SetProjectDescription( sDescription );
					}
				}
			},
			{ "Icon",
				[ & ]() {
					std::string sIconPath{
						projectInfo.GetFileIconPath() ? projectInfo.GetFileIconPath()->string() : "" };
					ImGui::InlineLabel( "Icon:" );
					ImGui::PushItemWidth( 256.f );
					ImGui::InputText( "##icon", &sIconPath, ImGuiInputTextFlags_ReadOnly );
					ImGui::SameLine();
					if ( ImGui::Button( "..."
										"##iconpath" ) )
					{
						auto optContentPath =
							projectInfo.TryGetFolderPath( Scion::Core::EProjectFolderType::Content );
						SCION_ASSERT( optContentPath && "Content folder not set correctly in project info." );
						FileDialog fd{};

						std::string sOpenIcoPath = fd.OpenFileDialog(
							"Open Icon File", optContentPath->string(), { "*.ico" }, "Ico Files (*.ico)" );

						if ( !sOpenIcoPath.empty() )
						{
							if ( sOpenIcoPath.starts_with( optContentPath->string() ) )
							{
								if ( sOpenIcoPath != sIconPath && fs::exists( fs::path{ sOpenIcoPath } ) )
								{
									projectInfo.SetFileIconPath( fs::path{ sOpenIcoPath } );
									sIconPath = sOpenIcoPath;
									m_bIconPathError = false;
								}
							}
							else
							{
								SCION_ERROR( "Failed to change icon. Path [{}] is invalid. Icons must be in the "
											"project content.",
											sOpenIcoPath );

								m_bIconPathError = true;
							}
						}
						else
						{
							m_bIconPathError = false;
						}
					}

					if ( auto* pIconTexture = projectInfo.GetIconTexturePtr() )
					{
						ImGui::SameLine( 0.f, 32.f );
						ImGui::Image( (ImTextureID)(intptr_t)pIconTexture->GetID(), ImVec2{ 64.f, 64.f } );
					}

					if ( m_bIconPathError )
					{
						ImGui::TextColored(
							ImVec4{ 1.f, 0.f, 0.f, 1.f },
							"Invalid path. The game icon must be in the content folder for the project." );
					}
				}
			},
			{ "GameType",
				[ & ]() {
					std::string sGameType{ coreGlobals.GetGameTypeStr( coreGlobals.GetGameType() ) };
					ImGui::InlineLabel( ICON_FA_GAMEPAD " Game Type:" );
					ImGui::ItemToolTip( "The type of game this is going to be." );
					if ( ImGui::BeginCombo( "##game_type", sGameType.c_str() ) )
					{
						for ( const auto& [ eType, sTypeStr ] : coreGlobals.GetGameTypesMap() )
						{
							if ( ImGui::Selectable( sTypeStr.c_str(), sTypeStr == sGameType ) )
							{
								sGameType = sTypeStr;
								coreGlobals.SetGameType( eType );
							}
						}

						ImGui::EndCombo();
					}
				}
			},
			{ "Default Scene",
				[ & ]() {
					std::string sDefaultScene{ projectInfo.GetDefaultScene() };
					ImGui::InlineLabel( ICON_FA_IMAGE " Default Scene" );
					ImGui::ItemToolTip( "The default scene to be loaded when the project is loaded." );
					if ( ImGui::BeginCombo( "##default_scene", sDefaultScene.c_str() ) )
					{
						for ( const auto& sSceneName : SCENE_MANAGER().GetSceneNames())
						{
							if ( ImGui::Selectable( sSceneName.c_str(), sSceneName == sDefaultScene ) )
							{
								sDefaultScene = sSceneName;
								projectInfo.SetDefaultScene(sDefaultScene);
							}
						}

						ImGui::EndCombo();
					}
				}
			}
		}
	};
}

ProjectSettingsDisplay::SettingCategory ProjectSettingsDisplay::CreatePhysicsSettings(
	Scion::Core::CoreEngineData& coreGlobals, Scion::Core::ProjectInfo& projectInfo,
	Scion::Core::ECS::MainRegistry& mainRegistry )
{
	return SettingCategory{
		.sName = "Physics",
		.items = {
			{ "Enabled",
				[ & ]() {
					bool bEnabled{ coreGlobals.IsPhysicsEnabled() };
					ImGui::InlineLabel( "Enable" );
					if ( ImGui::Checkbox( "##physicsEnable", &bEnabled ) )
					{
						bEnabled ? coreGlobals.EnablePhysics() : coreGlobals.DisablePhysics();
					}
				}
			},
			{ "Iterations",
				[ & ]() {
					int velocity{ coreGlobals.GetVelocityIterations() };
					int position{ coreGlobals.GetPositionIterations() };
					ImGui::InlineLabel( "Position" );
					if ( ImGui::InputInt( "##positionItr", &position ) )
					{
						coreGlobals.SetPositionIterations( position );
					}
					ImGui::InlineLabel( "Velocity" );
					if ( ImGui::InputInt( "##velocityItr", &velocity ) )
					{
						coreGlobals.SetVelocityIterations( velocity );
					}
				}
			},
			{ "Gravity",
				[ & ]() {
					float gravity{ coreGlobals.GetGravity() };
					ImGui::InlineLabel( "Gravity" );
					if ( ImGui::InputFloat( "##gravity", &gravity ) )
					{
						coreGlobals.SetGravity( gravity );
					}
				}
			},
			{ "Collision Categories",
				[ & ]() {
					static float gravity{ coreGlobals.GetGravity() };
					static int currentIndex{ 0 };
					auto filters = GetFilterStrings();

					std::vector<const char*> filterCStrs{};
					filterCStrs.reserve( filters.size() );
					for ( const auto& filter : filters )
						filterCStrs.push_back( filter.c_str() );

					ImGui::InlineLabel( "Collision Categories" );
					if ( ImGui::ListBox( "##collisionCategories",
										 &currentIndex,
										 filterCStrs.data(),
										 static_cast<int>( filterCStrs.size() ) ) )
					{
					}
				}
			},
		}
	};
}

void ProjectSettingsDisplay::DrawResolutionSettings( Scion::Core::CoreEngineData& coreGlobals )
{
	using namespace Scion::Core;

	const int currentWidth{ coreGlobals.WindowWidth() };
	const int currentHeight{ coreGlobals.WindowHeight() };

	ImGui::SeparatorText( "Window Size" );

	// The scene view follows the window size, so a change is announced to it
	auto applySize = [ & ]( int newWidth, int newHeight ) {
		coreGlobals.SetWindowWidth( newWidth );
		coreGlobals.SetWindowHeight( newHeight );

		if ( coreGlobals.WindowWidth() != currentWidth || coreGlobals.WindowHeight() != currentHeight )
		{
			EVENT_DISPATCHER().EmitEvent( Scion::Editor::Events::ViewportSizeChangedEvent{
				.width = coreGlobals.WindowWidth(), .height = coreGlobals.WindowHeight() } );
		}
	};

	std::string sPreview{ FormatScreenSize( currentWidth, currentHeight ) };
	if ( const auto match = FindScreenPreset( currentWidth, currentHeight ) )
	{
		sPreview += std::string{ " (" } + GetAspectRatioLabel( match->eRatio ) + ")";
	}
	else
	{
		sPreview += " (Custom)";
	}

	ImGui::InlineLabel( "Preset" );
	ImGui::ItemToolTip( "Fills in the width and height. A size that is not in the list is custom." );
	if ( ImGui::BeginCombo( "##windowpreset", sPreview.c_str() ) )
	{
		for ( const EAspectRatio eRatio : ASPECT_RATIOS )
		{
			ImGui::SeparatorText( GetAspectRatioLabel( eRatio ) );
			for ( const ScreenSize& size : GetScreenPresets( eRatio ) )
			{
				const bool bSelected{ size.width == currentWidth && size.height == currentHeight };
				const std::string sLabel{ FormatScreenSize( size ) };
				if ( ImGui::Selectable( sLabel.c_str(), bSelected ) )
				{
					applySize( size.width, size.height );
				}

				if ( bSelected )
				{
					ImGui::SetItemDefaultFocus();
				}
			}
		}
		ImGui::EndCombo();
	}

	// The value is applied when the field is left, so a half typed number is never used
	int width{ currentWidth };
	int height{ currentHeight };

	ImGui::InlineLabel( "Width" );
	ImGui::ItemToolTip( "Sizes are limited to 64 through 16384." );
	ImGui::InputInt( "##windowwidth", &width, 0, 0 );
	if ( ImGui::IsItemDeactivatedAfterEdit() )
	{
		applySize( width, currentHeight );
	}

	ImGui::InlineLabel( "Height" );
	ImGui::ItemToolTip( "Sizes are limited to 64 through 16384." );
	ImGui::InputInt( "##windowheight", &height, 0, 0 );
	if ( ImGui::IsItemDeactivatedAfterEdit() )
	{
		applySize( currentWidth, height );
	}

	ImGui::SeparatorText( "Window Mode" );

	struct ModeEntry
	{
		EWindowMode eMode;
		const char* pLabel;
	};

	static constexpr ModeEntry MODES[]{ { EWindowMode::Windowed, "Windowed" },
										{ EWindowMode::Borderless, "Borderless" },
										{ EWindowMode::Fullscreen, "Fullscreen" } };

	const EWindowMode eCurrentMode{ coreGlobals.GetWindowMode() };
	const char* pCurrentLabel{ "Windowed" };
	for ( const ModeEntry& entry : MODES )
	{
		if ( entry.eMode == eCurrentMode )
		{
			pCurrentLabel = entry.pLabel;
		}
	}

	ImGui::InlineLabel( "Mode" );
	ImGui::ItemToolTip( "How the packaged game opens its window." );
	if ( ImGui::BeginCombo( "##windowmode", pCurrentLabel ) )
	{
		for ( const ModeEntry& entry : MODES )
		{
			if ( ImGui::Selectable( entry.pLabel, entry.eMode == eCurrentMode ) )
			{
				coreGlobals.SetWindowMode( entry.eMode );
			}
		}
		ImGui::EndCombo();
	}

	bool bResizable{ coreGlobals.IsWindowResizable() };
	ImGui::BeginDisabled( !IsResizableAllowed( eCurrentMode ) );
	ImGui::InlineLabel( "Resizable" );
	ImGui::ItemToolTip( "Lets the player drag the window edges. Not available in fullscreen." );
	if ( ImGui::Checkbox( "##windowresizable", &bResizable ) )
	{
		coreGlobals.SetWindowResizable( bResizable );
	}
	ImGui::EndDisabled();
}

ProjectSettingsDisplay::SettingCategory ProjectSettingsDisplay::CreateGraphicsSettings(
	Scion::Core::CoreEngineData& coreGlobals, Scion::Core::ProjectInfo& projectInfo,
	Scion::Core::ECS::MainRegistry& mainRegistry )
{
	return SettingCategory{ "Graphics",
							{
								{ "Resolution", [&]() { DrawResolutionSettings( coreGlobals ); } },
								{ "Lighting",
								  [&]() {
									  ImGui::SeparatorText("Lighting");

									  bool bLightingEnabled{ coreGlobals.IsLightingEnabled() };
									  ImGui::InlineLabel("Enable Lighting");
									  ImGui::ItemToolTip("Turns on the light pass. Scenes are lit by their ambient light and light components.");
									  if (ImGui::Checkbox("##enablelighting", &bLightingEnabled))
									  {
										  coreGlobals.SetLightingEnabled(bLightingEnabled);
									  }

									  int maxLights{ coreGlobals.GetMaxLights() };
									  ImGui::InlineLabel("Max Lights");
									  ImGui::ItemToolTip("Lights beyond this are dropped, farthest from the camera first.");
									  if (ImGui::InputInt("##maxlights", &maxLights))
									  {
										  coreGlobals.SetMaxLights(maxLights);
									  }

									  ImGui::BeginDisabled(!coreGlobals.IsLightingEnabled());
									  bool bNormalMapsEnabled{ coreGlobals.AreNormalMapsEnabled() };
									  ImGui::InlineLabel("Normal Maps");
									  ImGui::ItemToolTip("Textures named <name>_n are used as normal maps for lighting.");
									  if (ImGui::Checkbox("##normalmaps", &bNormalMapsEnabled))
									  {
										  coreGlobals.SetNormalMapsEnabled(bNormalMapsEnabled);
									  }
									  ImGui::EndDisabled();
								}
							}
	}};
}

ProjectSettingsDisplay::SettingCategory ProjectSettingsDisplay::CreateAudioSettings(
	Scion::Core::CoreEngineData& coreGlobals, Scion::Core::ProjectInfo& projectInfo,
	Scion::Core::ECS::MainRegistry& mainRegistry )
{
	return SettingCategory{
		"Audio",
		{},
		{
			{
				"Global Overrides",
				{
					{
						"Overrides",
						[&]
						{
							ImGui::SeparatorText("Global Sound Overrides");
							ImGui::InlineLabel("Enable");
							ImGui::Checkbox("##enable_override", &projectInfo.GetAudioConfig().bGlobalOverrideEnabled);
							ImGui::InlineLabel("Volume");
							if (ImGui::InputInt("##override_volume", &projectInfo.GetAudioConfig().globalVolumeOverride))
							{
								projectInfo.GetAudioConfig().globalVolumeOverride =
									std::clamp(projectInfo.GetAudioConfig().globalVolumeOverride, 0, 100);
							}
						}
					}
				},
				{} 
			},
			{
				"Music Overrides",
				{
					{
						"Music Overrides",
						[&]
						{
							ImGui::SeparatorText("Music Channel Overrides");
							ImGui::InlineLabel("Enable");
							ImGui::ItemToolTip("Enables music channel override. If enabled, the volume set here will override other settings.");
							ImGui::Checkbox("##enable_music_override", &projectInfo.GetAudioConfig().bMusicVolumeOverrideEnabled);
							ImGui::InlineLabel("Volume");
							ImGui::ItemToolTip("Music channel volume override.");
							if (ImGui::InputInt("##override_music_volume", &projectInfo.GetAudioConfig().musicVolumeOverride))
							{
								projectInfo.GetAudioConfig().musicVolumeOverride=
									std::clamp(projectInfo.GetAudioConfig().musicVolumeOverride, 0, 100);
							}
						}
					}
				},
				{}
			},
			{
				"Sound fx Overrides",
				{
					{
						"SoundFx Overrides",
						[&]
						{
							ImGui::SeparatorText("Sound Fx Channel Settings");
							int allocatedChannels{ projectInfo.GetAudioConfig().GetAllocatedChannelCount() };
							ImGui::InlineLabel("Channels");
							ImGui::ItemToolTip("The number of allocated channels. Min 8 channels. Max 64 channels.");
							if (ImGui::InputInt("##channels_allocated", &allocatedChannels))
							{
								int newChannelCount{allocatedChannels - projectInfo.GetAudioConfig().GetAllocatedChannelCount() };
								if (newChannelCount != 0)
								{
									if (!projectInfo.GetAudioConfig().UpdateSoundChannels(newChannelCount))
									{
										SCION_ERROR("Failed to update sound channels.");
									}
								}
							}

							if (ImGui::BeginTable("ChannelTable", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg))
							{
								ImGui::TableSetupColumn("Channel");
								ImGui::TableSetupColumn("Enabled");
								ImGui::TableSetupColumn("Volume");
								ImGui::TableHeadersRow();

								for (const auto& [channelId, state] : projectInfo.GetAudioConfig().GetSoundChannelMap())
								{
									bool bEnabled{ state.first };
									int volume{ state.second };

									ImGui::TableNextRow();

									ImGui::TableSetColumnIndex(0);
									ImGui::Text("%d", channelId);

									ImGui::TableSetColumnIndex(1);
									if (ImGui::Checkbox(("##enabled_" + std::to_string(channelId)).c_str(), &bEnabled))
									{
										projectInfo.GetAudioConfig().EnableChannelOverride(channelId, bEnabled);
									}

									ImGui::TableSetColumnIndex(2);
									if (ImGui::SliderInt(("##volume_" + std::to_string(channelId)).c_str(), &volume, 0, 100))
									{
										projectInfo.GetAudioConfig().SetChannelVolume(channelId, volume);
									}
								}

								ImGui::EndTable();
							}
						}
					}
				},
				{}
			}
		}
	};
}

// clang-format on
ProjectSettingsDisplay::SettingCategory ProjectSettingsDisplay::CreateLayerSettings(
	Scion::Core::ProjectInfo& projectInfo )
{
	return SettingCategory{ "Layers", { { "Layers", [ & ]() { DrawLayerSettings( projectInfo ); } } } };
}

void ProjectSettingsDisplay::DrawLayerSettings( Scion::Core::ProjectInfo& projectInfo )
{
	auto& spriteLayers = projectInfo.GetSpriteLayers();

	ImGui::SeparatorText( "Render Layers" );
	ImGui::TextWrapped(
		"Layers are shared by every scene. The value is what is stored on sprites and tiles, "
		"the name is only a label. Leave gaps between the values so layers can be added in between later." );
	// Scenes that were never opened since the update still have their own layers. They are matched by name.
	std::string sLegacyScenes{};
	for ( const auto& [ sSceneName, pScene ] : SCENE_MANAGER().GetAllScenes() )
	{
		auto* pSceneObject = dynamic_cast<SceneObject*>( pScene.get() );
		if ( pSceneObject && pSceneObject->HasLegacyLayers() )
		{
			sLegacyScenes += sLegacyScenes.empty() ? sSceneName : ", " + sSceneName;
		}
	}

	if ( !sLegacyScenes.empty() )
	{
		ImGui::PushStyleColor( ImGuiCol_Text, ImVec4{ 1.f, 1.f, 0.f, 1.f } );
		ImGui::TextWrapped( "These scenes still have their old layers: %s. They are matched to the layers below by "
							"name when they are opened. Open and save them before renaming or deleting layers.",
							sLegacyScenes.c_str() );
		ImGui::PopStyleColor();
	}

	ImGui::AddSpaces( 2 );

	if ( m_NewLayerValue < 0 )
	{
		m_NewLayerValue = std::max( spriteLayers.GetNextFreeValue(), Scion::Core::MIN_SPRITE_LAYER );
	}

	ImGui::InlineLabel( "Name" );
	ImGui::InputText( "##new_layer_name", &m_sNewLayerName );
	ImGui::InlineLabel( "Value" );
	ImGui::ItemToolTip( "The number stored on sprites and tiles. It cannot be changed once the layer is created." );
	ImGui::InputInt( "##new_layer_value", &m_NewLayerValue, 1, Scion::Core::SPRITE_LAYER_STEP );

	if ( ImGui::Button( ICON_FA_PLUS_CIRCLE " Add Layer" ) )
	{
		std::string sError{};
		if ( spriteLayers.AddLayer( m_sNewLayerName, m_NewLayerValue, sError ) )
		{
			m_sNewLayerName.clear();
			m_NewLayerValue = -1;
			m_sLayerError.clear();
		}
		else
		{
			m_sLayerError = sError;
		}
	}

	if ( !m_sLayerError.empty() )
	{
		ImGui::TextColored( ImVec4{ 1.f, 0.f, 0.f, 1.f }, "%s", m_sLayerError.c_str() );
	}

	ImGui::AddSpaces( 2 );

	int commitRename{ -1 };

	if ( ImGui::BeginTable( "##project_layers", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg ) )
	{
		ImGui::TableSetupColumn( "Name", ImGuiTableColumnFlags_WidthStretch );
		ImGui::TableSetupColumn( "Value", ImGuiTableColumnFlags_WidthFixed, 80.f );
		ImGui::TableSetupColumn( "##actions", ImGuiTableColumnFlags_WidthFixed, 40.f );
		ImGui::TableHeadersRow();

		for ( const auto& layer : spriteLayers.GetLayers() )
		{
			ImGui::TableNextRow();
			ImGui::PushID( layer.layer );

			ImGui::TableSetColumnIndex( 0 );
			if ( m_RenamingLayer == layer.layer )
			{
				if ( m_bFocusRename )
				{
					ImGui::SetKeyboardFocusHere();
					m_bFocusRename = false;
				}

				ImGui::SetNextItemWidth( -FLT_MIN );
				if ( ImGui::InputText( "##rename", &m_sRenameLayerBuf, ImGuiInputTextFlags_EnterReturnsTrue ) )
				{
					commitRename = layer.layer;
				}
				else if ( ImGui::IsItemDeactivated() )
				{
					m_RenamingLayer = -1;
					m_sLayerError.clear();
				}
			}
			else
			{
				ImGui::TextUnformatted( layer.sLayerName.c_str() );
				ImGui::ItemToolTip( "Double click to rename." );
				if ( ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( 0 ) )
				{
					m_RenamingLayer = layer.layer;
					m_sRenameLayerBuf = layer.sLayerName;
					m_bFocusRename = true;
					m_sLayerError.clear();
				}
			}

			ImGui::TableSetColumnIndex( 1 );
			ImGui::Text( "%d", layer.layer );

			ImGui::TableSetColumnIndex( 2 );
			if ( ImGui::Button( ICON_FA_TRASH ) )
			{
				m_PendingDeleteLayer = layer.layer;
				m_bOpenDeletePopup = true;
			}
			ImGui::ItemToolTip( "Delete the layer definition." );

			ImGui::PopID();
		}

		ImGui::EndTable();
	}

	// Apply the rename after the loop. The layer list cannot change while it is being drawn.
	if ( commitRename >= 0 )
	{
		std::string sError{};
		if ( spriteLayers.RenameLayer( commitRename, m_sRenameLayerBuf, sError ) )
		{
			m_RenamingLayer = -1;
			m_sLayerError.clear();
		}
		else
		{
			// Keep the edit open so the name can be fixed.
			m_sLayerError = sError;
			m_bFocusRename = true;
		}
	}

	if ( m_bOpenDeletePopup )
	{
		ImGui::OpenPopup( "Delete Layer##ProjectLayer" );
		m_bOpenDeletePopup = false;
	}

	if ( ImGui::BeginPopupModal( "Delete Layer##ProjectLayer", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		const auto* pLayer = spriteLayers.FindByValue( m_PendingDeleteLayer );

		ImGui::TextColored(
			ImVec4{ 1.f, 1.f, 0.f, 1.f }, "Delete the layer [%s]?", pLayer ? pLayer->sLayerName.c_str() : "Unknown" );
		ImGui::PushTextWrapPos( ImGui::GetFontSize() * 30.f );
		ImGui::TextWrapped( "Only the layer definition is removed. Sprites and tiles that use the value %d keep it "
							"and show as \"Undefined (%d)\" until the layer is defined again.",
							m_PendingDeleteLayer,
							m_PendingDeleteLayer );
		ImGui::PopTextWrapPos();

		if ( ImGui::Button( "Ok" ) )
		{
			spriteLayers.RemoveLayer( m_PendingDeleteLayer );
			m_RenamingLayer = -1;
			m_PendingDeleteLayer = -1;
			m_NewLayerValue = -1;
			m_sLayerError.clear();
			ImGui::CloseCurrentPopup();
		}

		ImGui::SameLine();

		if ( ImGui::Button( "Cancel" ) )
		{
			m_PendingDeleteLayer = -1;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
}

} // namespace Scion::Editor
