#include "editor/displays/ProjectModals.h"
#include "editor/events/EditorEventTypes.h"
#include "editor/utilities/EditorUtilities.h"

#include "Core/ECS/MainRegistry.h"
#include "Core/Events/EventDispatcher.h"

#include "Logger/Logger.h"
#include "ScionFilesystem/Dialogs/FileDialog.h"
#include "ScionUtilities/HelperUtilities.h"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <cfloat>

namespace
{
constexpr const char* NEW_POPUP_NAME{ "New Project##ProjectModal" };
constexpr const char* OPEN_POPUP_NAME{ "Open Project##ProjectModal" };

constexpr float MODAL_MIN_WIDTH{ 560.f };
constexpr float BROWSE_BTN_WIDTH{ 80.f };
constexpr float LABEL_WIDTH{ 80.f };
constexpr float RECENT_LIST_HEIGHT{ 170.f };

const ImVec4 COL_ERROR{ 1.f, 0.35f, 0.35f, 1.f };
const ImVec4 COL_WARNING{ 1.f, 0.78f, 0.25f, 1.f };
const ImVec4 COL_DIM{ 0.6f, 0.6f, 0.6f, 1.f };

void CenterNextModal()
{
	ImGui::SetNextWindowPos( ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2{ 0.5f, 0.5f } );
	ImGui::SetNextWindowSizeConstraints( ImVec2{ MODAL_MIN_WIDTH, 0.f }, ImVec2{ FLT_MAX, FLT_MAX } );
}

void DrawColoredWrapped( const ImVec4& color, const std::string& sText )
{
	ImGui::PushStyleColor( ImGuiCol_Text, color );
	ImGui::TextWrapped( "%s", sText.c_str() );
	ImGui::PopStyleColor();
}
} // namespace

namespace Scion::Editor
{

ProjectModals::ProjectModals()
	: m_Recents{}
	, m_sNewName{}
	, m_sNewLocation{}
	, m_sOpenPath{}
	, m_sError{}
	, m_SelectedRecent{ -1 }
	, m_bOpenNewRequested{ false }
	, m_bOpenOpenRequested{ false }
	, m_bSwitching{ false }
	, m_bCloseModal{ false }
{
	ADD_EVENT_HANDLER( Scion::Editor::Events::OpenProjectModalEvent, &ProjectModals::OnOpenModal, *this );
	ADD_EVENT_HANDLER( Scion::Editor::Events::ProjectSwitchResultEvent, &ProjectModals::OnSwitchResult, *this );
}

void ProjectModals::Draw()
{
	HandleShortcuts();
	BeginRequests();
	DrawNewModal();
	DrawOpenModal();
}

void ProjectModals::OnOpenModal( Scion::Editor::Events::OpenProjectModalEvent& openEvent )
{
	if ( m_bSwitching )
		return;

	if ( openEvent.eModal == Events::EProjectModal::New )
		m_bOpenNewRequested = true;
	else
		m_bOpenOpenRequested = true;
}

void ProjectModals::OnSwitchResult( Scion::Editor::Events::ProjectSwitchResultEvent& resultEvent )
{
	m_bSwitching = false;

	if ( resultEvent.bSuccess )
	{
		m_sError.clear();
		m_sNewName.clear();
		m_sOpenPath.clear();
		m_SelectedRecent = -1;
		m_bCloseModal = true;
	}
	else
	{
		m_sError = resultEvent.sError;
	}
}

void ProjectModals::HandleShortcuts()
{
	const auto& io = ImGui::GetIO();
	if ( io.WantTextInput || m_bSwitching || ImGui::IsPopupOpen( nullptr, ImGuiPopupFlags_AnyPopupId ) )
		return;

	if ( io.KeyCtrl && ImGui::IsKeyPressed( ImGuiKey_N, false ) )
		m_bOpenNewRequested = true;
	else if ( io.KeyCtrl && ImGui::IsKeyPressed( ImGuiKey_O, false ) )
		m_bOpenOpenRequested = true;
}

void ProjectModals::BeginRequests()
{
	if ( m_bOpenNewRequested )
	{
		m_bOpenNewRequested = false;
		m_sError.clear();
		m_bCloseModal = false;

		if ( m_sNewLocation.empty() )
			m_sNewLocation = DEFAULT_PROJECT_PATH;

		ImGui::OpenPopup( NEW_POPUP_NAME );
	}

	if ( m_bOpenOpenRequested )
	{
		m_bOpenOpenRequested = false;
		m_sError.clear();
		m_bCloseModal = false;
		m_SelectedRecent = -1;
		m_Recents.Load();

		ImGui::OpenPopup( OPEN_POPUP_NAME );
	}
}

std::string ProjectModals::ValidateNew() const
{
	if ( m_sNewName.empty() )
		return "Enter a project name.";

	if ( m_sNewName.find_first_of( "/\\:*?\"<>|" ) != std::string::npos )
		return "The project name contains characters that are not allowed.";

	if ( m_sNewLocation.empty() )
		return "Choose a location for the project.";

	const fs::path location{ m_sNewLocation };
	if ( IsReservedPathOrFile( location ) )
		return "The location [" + m_sNewLocation + "] is reserved. Please choose a different location.";

	std::error_code ec{};
	if ( fs::exists( location / m_sNewName / "SCION_2D", ec ) )
		return "A project named [" + m_sNewName + "] already exists at that location.";

	return {};
}

std::string ProjectModals::ValidateOpen() const
{
	if ( m_sOpenPath.empty() )
		return "Choose a project file.";

	std::error_code ec{};
	const fs::path projectFile{ m_sOpenPath };
	if ( !fs::is_regular_file( projectFile, ec ) )
		return "File not found: " + m_sOpenPath;

	if ( projectFile.extension().string() != std::string{ S2D_PRJ_FILE_EXT } )
		return "The file is not a Scion2D project file (.s2dprj).";

	return {};
}

void ProjectModals::SendCreateRequest()
{
	m_sError.clear();
	m_bSwitching = true;

	Events::ProjectSwitchRequestEvent request{
		.eType = Events::EProjectSwitchType::Create, .sName = m_sNewName, .sPath = m_sNewLocation };

	EVENT_DISPATCHER().EmitEvent( request );
}

void ProjectModals::SendOpenRequest()
{
	m_sError.clear();
	m_bSwitching = true;

	Events::ProjectSwitchRequestEvent request{ .eType = Events::EProjectSwitchType::Open, .sPath = m_sOpenPath };

	EVENT_DISPATCHER().EmitEvent( request );
}

void ProjectModals::DrawSwitching()
{
	ImGui::Spacing();
	ImGui::TextUnformatted( "Switching project..." );
	ImGui::Spacing();
}

void ProjectModals::DrawError() const
{
	if ( !m_sError.empty() )
	{
		ImGui::Spacing();
		DrawColoredWrapped( COL_ERROR, m_sError );
	}
}

void ProjectModals::DrawNewModal()
{
	CenterNextModal();

	// No close button and no escape while the switch is running
	if ( !ImGui::BeginPopupModal( NEW_POPUP_NAME, nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
		return;

	if ( m_bCloseModal )
	{
		m_bCloseModal = false;
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}

	if ( m_bSwitching )
	{
		DrawSwitching();
		ImGui::EndPopup();
		return;
	}

	const float inputWidth{ ImGui::GetContentRegionAvail().x - LABEL_WIDTH };

	ImGui::TextUnformatted( "Name" );
	ImGui::SameLine( LABEL_WIDTH );
	ImGui::SetNextItemWidth( inputWidth );
	ImGui::InputText( "##NewProjectName", &m_sNewName );

	ImGui::TextUnformatted( "Location" );
	ImGui::SameLine( LABEL_WIDTH );
	ImGui::SetNextItemWidth( inputWidth - BROWSE_BTN_WIDTH - 6.f );
	ImGui::InputText( "##NewProjectLocation", &m_sNewLocation );
	ImGui::SameLine( 0.f, 6.f );
	if ( ImGui::Button( "Browse##NewProject", ImVec2{ BROWSE_BTN_WIDTH, 0.f } ) )
	{
		Scion::Filesystem::FileDialog fd{};
		const auto sFolder = fd.SelectFolderDialog( "Select Project Location", m_sNewLocation );
		if ( !sFolder.empty() )
			m_sNewLocation = sFolder;
	}

	if ( !m_sNewName.empty() && !m_sNewLocation.empty() )
	{
		ImGui::Spacing();
		const fs::path fullPath{ fs::path{ m_sNewLocation } / m_sNewName };
		DrawColoredWrapped( COL_DIM, "Path: " + fullPath.string() );
	}

	ImGui::Spacing();
	DrawColoredWrapped( COL_WARNING, "The current project will be saved and closed." );

	const std::string sValidation{ ValidateNew() };
	if ( !sValidation.empty() && !m_sNewName.empty() )
	{
		ImGui::Spacing();
		DrawColoredWrapped( COL_ERROR, sValidation );
	}

	DrawError();

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	ImGui::BeginDisabled( !sValidation.empty() );
	if ( ImGui::Button( "Create", ImVec2{ 120.f, 0.f } ) )
		SendCreateRequest();
	ImGui::EndDisabled();

	ImGui::SameLine();
	if ( ImGui::Button( "Cancel", ImVec2{ 120.f, 0.f } ) )
		ImGui::CloseCurrentPopup();

	ImGui::EndPopup();
}

void ProjectModals::DrawOpenModal()
{
	CenterNextModal();

	if ( !ImGui::BeginPopupModal( OPEN_POPUP_NAME, nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
		return;

	if ( m_bCloseModal )
	{
		m_bCloseModal = false;
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}

	if ( m_bSwitching )
	{
		DrawSwitching();
		ImGui::EndPopup();
		return;
	}

	ImGui::TextUnformatted( "Project File" );
	ImGui::SetNextItemWidth( ImGui::GetContentRegionAvail().x - BROWSE_BTN_WIDTH - 6.f );
	ImGui::InputText( "##OpenProjectPath", &m_sOpenPath );
	ImGui::SameLine( 0.f, 6.f );
	if ( ImGui::Button( "Browse##OpenProject", ImVec2{ BROWSE_BTN_WIDTH, 0.f } ) )
	{
		Scion::Filesystem::FileDialog fd{};
		const auto sFile = fd.OpenFileDialog( "Open Project", "", { "*.s2dprj" }, "Scion2D Project (*.s2dprj)" );
		if ( !sFile.empty() )
		{
			m_sOpenPath = sFile;
			m_SelectedRecent = -1;
		}
	}

	ImGui::Spacing();
	ImGui::TextUnformatted( "Recent Projects" );

	const auto& recents = m_Recents.GetProjects();
	ImGui::BeginChild( "##RecentProjectsList", ImVec2{ 0.f, RECENT_LIST_HEIGHT }, true );

	if ( recents.empty() )
	{
		DrawColoredWrapped( COL_DIM, "No recent projects." );
	}

	for ( int i{ 0 }; i < static_cast<int>( recents.size() ); ++i )
	{
		const auto& recent = recents[ i ];

		ImGui::PushID( i );
		ImGui::BeginDisabled( !recent.bPathExists );

		const std::string sLabel{ recent.sName + "   " + recent.sLastOpenedStr };
		if ( ImGui::Selectable( sLabel.c_str(), m_SelectedRecent == i ) )
		{
			m_SelectedRecent = i;
			m_sOpenPath = recent.sProjectPath;
		}

		ImGui::EndDisabled();
		if ( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
			ImGui::SetTooltip( "%s", recent.sProjectPath.c_str() );

		ImGui::PopID();
	}

	ImGui::EndChild();

	ImGui::Spacing();
	DrawColoredWrapped( COL_WARNING, "The current project will be saved and closed." );

	const std::string sValidation{ ValidateOpen() };
	if ( !sValidation.empty() && !m_sOpenPath.empty() )
	{
		ImGui::Spacing();
		DrawColoredWrapped( COL_ERROR, sValidation );
	}

	DrawError();

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	ImGui::BeginDisabled( !sValidation.empty() );
	if ( ImGui::Button( "Open", ImVec2{ 120.f, 0.f } ) )
		SendOpenRequest();
	ImGui::EndDisabled();

	ImGui::SameLine();
	if ( ImGui::Button( "Cancel", ImVec2{ 120.f, 0.f } ) )
		ImGui::CloseCurrentPopup();

	ImGui::EndPopup();
}

} // namespace Scion::Editor

