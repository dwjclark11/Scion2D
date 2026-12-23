#include "editor/displays/ContentDisplay.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Resources/AssetManager.h"
#include "ScionUtilities/ScionUtilities.h"
#include "ScionUtilities/HelperUtilities.h"
#include "ScionFilesystem/Dialogs/FileDialog.h"
#include "editor/utilities/EditorUtilities.h"
#include "editor/utilities/EditorState.h"
#include "editor/utilities/imgui/ImGuiUtils.h"
#include "editor/utilities/fonts/IconsFontAwesome5.h"
#include "Logger/Logger.h"

#include "editor/events/EditorEventTypes.h"
#include "Core/CoreUtilities/ProjectInfo.h"
#include "Core/Events/EventDispatcher.h"

#include "ScionFilesystem/Process/FileProcessor.h"
#include "ScionFilesystem/Serializers/LuaSerializer.h"

#include <Rendering/Essentials/Texture.h>
#include <algorithm>
#include <cctype>
#include <imgui.h>
#include <imgui_stdlib.h>

using namespace Scion::Editor::Events;
using namespace Scion::Filesystem;

namespace fs = std::filesystem;

namespace
{
// How long the list of the folder is trusted before it is read again
constexpr double CONTENT_REFRESH_SECONDS{ 0.25 };

std::string ToLowerAscii( std::string sText )
{
	std::ranges::transform(
		sText, sText.begin(), []( unsigned char c ) { return static_cast<char>( std::tolower( c ) ); } );
	return sText;
}
} // namespace

namespace Scion::Editor
{
ContentDisplay::ContentDisplay()
	: m_pFileDispatcher{ std::make_unique<Scion::Core::Events::EventDispatcher>() }
	, m_CurrentDir{ *MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>()->TryGetFolderPath(
		  Scion::Core::EProjectFolderType::Content ) }
	, m_sFilepathToAction{}
	, m_Selected{ -1 }
	, m_eFileAction{ Events::EFileAction::NoAction }
	, m_eCreateAction{ Events::EContentCreateAction::NoAction }
	, m_bItemCut{ false }
	, m_bWindowHovered{ false }
	, m_bWindowBoundsValid{ false }
	, m_WindowMinX{ 0.f }
	, m_WindowMinY{ 0.f }
	, m_WindowMaxX{ 0.f }
	, m_WindowMaxY{ 0.f }
	, m_Entries{}
	, m_ListedDir{}
	, m_LastRefreshTime{ 0.0 }
	, m_bRefreshEntries{ true }
{
	ADD_EVENT_HANDLER( FileEvent, &ContentDisplay::HandleFileEvent, *this );
	m_pFileDispatcher->AddHandler<FileEvent, &ContentDisplay::HandleFileEvent>( *this );
}

ContentDisplay::~ContentDisplay() = default;

void ContentDisplay::OnProjectChanged()
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	if ( auto optContentPath = pProjectInfo->TryGetFolderPath( Scion::Core::EProjectFolderType::Content ) )
	{
		m_CurrentDir = *optContentPath;
	}

	m_pFileDispatcher->ClearQueue();
	m_sFilepathToAction.clear();
	m_Selected = -1;
	m_eFileAction = Events::EFileAction::NoAction;
	m_eCreateAction = Events::EContentCreateAction::NoAction;
	m_bItemCut = false;
	m_Entries.clear();
	m_ListedDir.clear();
	m_bRefreshEntries = true;
}

void ContentDisplay::Update()
{
	m_pFileDispatcher->UpdateAll();
}

void ContentDisplay::Draw()
{
	m_bWindowBoundsValid = false;

	if ( auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>() )
	{
		if ( !pEditorState->IsDisplayOpen( EDisplay::ContentBrowser ) )
		{
			return;
		}
	}

	if ( !ImGui::Begin( ICON_FA_FOLDER " Content Browser###ContentDisplay" ) )
	{
		ImGui::End();
		return;
	}

	const ImVec2 windowPos{ ImGui::GetWindowPos() };
	const ImVec2 windowSize{ ImGui::GetWindowSize() };
	m_WindowMinX = windowPos.x;
	m_WindowMinY = windowPos.y;
	m_WindowMaxX = windowPos.x + windowSize.x;
	m_WindowMaxY = windowPos.y + windowSize.y;
	m_bWindowBoundsValid = true;

	const auto& windowWidth = ImGui::GetWindowWidth();
	int numCols = static_cast<int>( windowWidth / 128 );

	if ( numCols == 0 )
	{
		ImGui::End();
		return;
	}

	// There is no content folder when a project switch failed and nothing is loaded
	std::error_code dirEc{};
	if ( m_CurrentDir.empty() || !fs::is_directory( m_CurrentDir, dirEc ) )
	{
		ImGui::TextUnformatted( "No project is loaded." );
		ImGui::End();
		return;
	}

	DrawToolbar();

	// Draw from a list that was read earlier. Another program saving a file creates, locks and renames temp files,
	// so reading the folder while drawing can fail or find a file that is gone a moment later.
	const double now{ ImGui::GetTime() };
	if ( m_bRefreshEntries || m_ListedDir != m_CurrentDir || now - m_LastRefreshTime >= CONTENT_REFRESH_SECONDS )
	{
		RefreshEntries();
		m_LastRefreshTime = now;
	}

	const auto size = static_cast<int>( m_Entries.size() );
	int numRows = size / numCols < 1 ? 1 : ( size / numCols ) + 1;
	size_t entryIndex{ 0 };

	if ( ImGui::BeginTable( "Content", numCols, IMGUI_NORMAL_TABLE_FLAGS ) )
	{
		m_bWindowHovered = ImGui::IsWindowHovered();
		static ImGuiID popID = 0;

		for ( int i = 0; i < numRows; i++ )
		{
			ImGui::TableNextRow();
			for ( int j = 0; j < numCols; j++ )
			{
				if ( entryIndex >= m_Entries.size() )
					break;

				const auto& entry = m_Entries[ entryIndex ];
				const auto& path = entry.path;
				const auto& filenameStr = entry.sFilename;

				ImGui::TableSetColumnIndex( j );
				ImGui::PushID( j + j + i );
				int id = j + j + i;

				if ( m_Selected == id )
				{
					ImGui::TableSetBgColor( ImGuiTableBgTarget_CellBg,
											ImGui::GetColorU32( ImVec4{ 0.f, 0.9f, 0.f, 0.3f } ) );
				}

				const auto* icon = GetIconTexture( entry.eType );
				if ( !icon )
					icon = GetIconTexture( EFileType::TXT );

				const ImTextureID iconId{ icon ? (ImTextureID)(intptr_t)icon->GetID() : (ImTextureID)0 };
				static bool bItemPop{ false };

				std::string contentBtn = "##content_" + std::to_string( id );
				if ( entry.bIsDirectory )
				{
					// Change to the next Directory
					ImGui::ImageButton( contentBtn.c_str(), iconId, ImVec2{ 80.f, 80.f } );
					if ( ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( 0 ) )
					{
						m_CurrentDir /= path.filename();
						m_Selected = -1;
					}
					else if ( ImGui::IsItemHovered() && ImGui::IsMouseClicked( 0 ) )
					{
						m_Selected = id;
					}
					else if ( !ImGui::IsItemHovered() && ImGui::IsWindowHovered() && ImGui::IsMouseClicked( 0 ) )
					{
						m_Selected = -1;
					}
				}
				else
				{
					ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 0.0f, 0.0f } );
					ImGui::ImageButton( contentBtn.c_str(), iconId, ImVec2{ 80.f, 80.f } );
					ImGui::PopStyleVar( 1 );

					if ( ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( 0 ) )
					{
						Scion::Filesystem::FileProcessor fp{};
						if ( !fp.OpenApplicationFromFile( path.string(), {} ) )
						{
							SCION_ERROR( "Failed to open file {}", path.string() );
						}
					}
					else if ( ImGui::IsItemHovered() && ImGui::IsMouseClicked( 0 ) )
					{
						m_Selected = id;
					}
				}

				if ( ImGui::BeginPopupContextItem() )
				{
					popID = ImGui::GetItemID();
					ImGui::SeparatorText( "Common" );
					if ( m_bItemCut )
					{
						ImGui::BeginDisabled();
						ImGui::Selectable( ICON_FA_CUT " Cut" );
						ImGui::EndDisabled();
					}
					else
					{
						if ( ImGui::Selectable( ICON_FA_CUT " Cut" ) )
						{
							m_sFilepathToAction = path.string();
							m_bItemCut = true;
						}

						if ( ImGui::Selectable( ICON_FA_TRASH " Delete" ) )
						{
							if ( m_Selected == id )
							{
								m_sFilepathToAction = path.string();
								m_eFileAction = Events::EFileAction::Delete;
							}
						}
					}

					if ( ImGui::Selectable( ICON_FA_PEN " Rename" ) )
					{
						// TODO: Rename file
					}

					ImGui::SeparatorText( "File Exporer" );

					if ( ImGui::Selectable( ICON_FA_FILE_ALT " Open File Location" ) )
					{
						Scion::Filesystem::FileProcessor fp{};
						if ( !fp.OpenFileLocation( path.string() ) )
						{
							SCION_ERROR( "Failed to open file location [{}]", path.string() );
						}
					}

					bItemPop = true;
					ImGui::EndPopup();
				}

				ImGui::SetNextItemWidth( 80.f );
				ImGui::TextWrappedString( filenameStr );

				if ( !ImGui::IsPopupOpen( "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel ) && bItemPop )
				{
					popID = 0;
					bItemPop = false;
				}

				ImGui::PopID();
				++entryIndex;
			}
		}

		if ( popID == 0 )
		{
			if ( ImGui::BeginPopupContextWindow() )
			{
				if ( m_bItemCut && !m_sFilepathToAction.empty() )
				{
					if ( ImGui::Selectable( ICON_FA_PASTE " Paste" ) )
					{
						m_pFileDispatcher->EnqueueEvent(
							FileEvent{ .eAction = EFileAction::Paste, .sFilepath = m_sFilepathToAction } );
					}
				}
				else
				{
					ImGui::BeginDisabled();
					ImGui::Selectable( ICON_FA_PASTE " Paste" );
					ImGui::EndDisabled();
				}

				ImGui::SeparatorText( "Folder" );

				if ( ImGui::Selectable( ICON_FA_FOLDER_PLUS " New Folder" ) )
				{
					m_sFilepathToAction = m_CurrentDir.string();
					m_eCreateAction = Events::EContentCreateAction::Folder;
				}

				ImGui::SeparatorText( "Scripting" );

				if ( ImGui::Selectable( ICON_FA_FILE " Create Lua Class" ) )
				{
					m_sFilepathToAction = m_CurrentDir.string();
					m_eCreateAction = Events::EContentCreateAction::LuaClass;
				}
				ImGui::ItemToolTip( "Generates an empty lua class." );

				if ( ImGui::Selectable( ICON_FA_FILE " Create Lua State Class" ) )
				{
					m_sFilepathToAction = m_CurrentDir.string();
					m_eCreateAction = Events::EContentCreateAction::LuaStateClass;
				}
				ImGui::ItemToolTip( "Generates an empty lua class with a Scion state implementation." );

				if ( ImGui::Selectable( ICON_FA_FILE " Create Lua Table" ) )
				{
					m_sFilepathToAction = m_CurrentDir.string();
					m_eCreateAction = Events::EContentCreateAction::LuaTable;
				}
				ImGui::ItemToolTip( "Generates an empty lua table." );

				if ( ImGui::Selectable( ICON_FA_FILE " Create Lua File" ) )
				{
					m_sFilepathToAction = m_CurrentDir.string();
					m_eCreateAction = Events::EContentCreateAction::EmptyLuaFile;
				}
				ImGui::ItemToolTip( "Generates an empty lua File." );

				ImGui::EndPopup();
			}
		}

		ImGui::EndTable();
	}

	HandlePopups();

	ImGui::End();
}

void ContentDisplay::RefreshEntries()
{
	m_bRefreshEntries = false;

	std::vector<ContentEntry> entries;
	bool bListed{ true };

	try
	{
		std::error_code ec{};
		fs::directory_iterator itr{ m_CurrentDir, fs::directory_options::skip_permission_denied, ec };
		const fs::directory_iterator end{};

		while ( !ec && itr != end )
		{
			// Only the error code overloads are used. A temp file that is gone or locked is left out of the list.
			std::error_code entryEc{};
			const bool bIsDirectory{ itr->is_directory( entryEc ) };
			if ( !entryEc )
			{
				ContentEntry entry;
				entry.path = itr->path();
				entry.sFilename = entry.path.filename().string();
				entry.sSortKey = ToLowerAscii( entry.sFilename );
				entry.bIsDirectory = bIsDirectory;
				entry.eType = GetFileType( entry.path, bIsDirectory );
				entries.push_back( std::move( entry ) );
			}

			itr.increment( ec );
		}

		bListed = !ec;
	}
	catch ( const std::exception& )
	{
		bListed = false;
	}

	if ( !bListed )
	{
		// Keep the last list while the same folder is shown, the next refresh tries again.
		// The items of another folder would be wrong to show.
		if ( m_ListedDir != m_CurrentDir )
		{
			m_Entries.clear();
			m_ListedDir = m_CurrentDir;
		}

		return;
	}

	// The same order every time, and the same as the file explorer. Items keep their place between refreshes.
	std::ranges::sort( entries, []( const ContentEntry& a, const ContentEntry& b ) {
		if ( a.sSortKey != b.sSortKey )
			return a.sSortKey < b.sSortKey;

		return a.sFilename < b.sFilename;
	} );

	m_Entries = std::move( entries );
	m_ListedDir = m_CurrentDir;
}

void ContentDisplay::DrawToolbar()
{
	ImGui::Separator();

	if ( ImGui::Button( ICON_FA_FOLDER_PLUS ) )
	{
		m_sFilepathToAction = m_CurrentDir.string();
		m_eCreateAction = Events::EContentCreateAction::Folder;
	}
	ImGui::ItemToolTip( "Create Folder" );
	ImGui::SameLine( 0.f, 16.f );

	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	auto optContentPath = pProjectInfo->TryGetFolderPath( Scion::Core::EProjectFolderType::Content );
	SCION_ASSERT( optContentPath && "Content path has not be setup correctly in project info." );

	const auto& savedPath = optContentPath->string();
	std::string pathStr{ m_CurrentDir.string() };
	std::string pathToSplit = pathStr.substr( pathStr.find( savedPath ) + savedPath.size() - CONTENT_FOLDER.size() );
	auto dir = SplitStr( pathToSplit, PATH_SEPARATOR );

	// List all of the folders as buttons -- TODO: Possibly Truncate folders if too deep.
	for ( size_t i = 0; i < dir.size(); i++ )
	{
		// Folders can have the same name if they are not in the same folder.
		// This will cause an ImGui issue because a button has the same ID. Append the index to the folder name.
		std::string sFolderName{ fmt::format( "{}##_{}", dir[ i ], i ) };
		if ( ImGui::Button( sFolderName.c_str() ) )
		{
			fs::path rebuildPath;
			for ( size_t j = 0; j <= i; j++ )
			{
				// We don't want to add the content folder to the path.
				if ( rebuildPath.empty() && dir[ j ] == CONTENT_FOLDER )
				{
					continue;
				}

				rebuildPath /= dir[ j ];
			}

			fs::path finalPath{ savedPath };
			if ( !rebuildPath.empty() )
			{
				finalPath /= rebuildPath;
			}

			m_CurrentDir = finalPath;
		}

		ImGui::SameLine();
		ImGui::PushStyleColor( ImGuiCol_Button, BLACK_TRANSPARENT );
		ImGui::PushStyleColor( ImGuiCol_ButtonHovered, BLACK_TRANSPARENT );
		ImGui::PushStyleColor( ImGuiCol_ButtonActive, BLACK_TRANSPARENT );
		ImGui::Button( fmt::format( "{}##{}", ICON_FA_ANGLE_RIGHT, i ).c_str(), { 16.f, 18.f } );
		ImGui::PopStyleColor( 3 );

		if ( i < dir.size() - 1 )
		{
			ImGui::SameLine();
		}
	}

	ImGui::Separator();
}

void ContentDisplay::CopyDroppedFile( const std::string& sFileToCopy, const std::filesystem::path& droppedPath )
{
	if ( droppedPath.empty() )
		return;

	std::error_code ec;
	if ( !fs::exists( droppedPath, ec ) )
	{
		SCION_ERROR( "Failed to copy dropped file: {} - {}", sFileToCopy, ec.message() );
		return;
	}

	fs::path source{ sFileToCopy };
	fs::path destination = fs::is_directory( droppedPath ) ? droppedPath : droppedPath.parent_path();
	destination /= source.filename();

	SCION_LOG( "Source: {}", sFileToCopy );
	SCION_LOG( "Destination {}", destination.string() );

	if ( fs::is_directory( source ) )
	{
		fs::copy( source, destination, fs::copy_options::recursive, ec );
		if ( ec )
		{
			SCION_ERROR( "Failed to copy the director [{}] -- {}", sFileToCopy, ec.message() );
		}
	}
	else if ( !fs::copy_file( source, destination, ec ) )
	{
		SCION_ERROR( "Failed to copy the file [{}] -- {}", sFileToCopy, ec.message() );
	}
}

void ContentDisplay::MoveFolderOrFile( const std::filesystem::path& movedPath, const std::filesystem::path& path )
{
	if ( !fs::is_directory( movedPath ) )
	{
		fs::rename( movedPath, path / movedPath.filename() );
	}
	else
	{
		auto foundFolder = fs::path{ GET_SUBSTRING( movedPath.string(), std::string{ PATH_SEPARATOR } ) };
		try
		{
			if ( !fs::is_empty( movedPath ) )
			{
				for ( const auto& entry : fs::recursive_directory_iterator( movedPath ) )
				{
					auto newPath = path / foundFolder;
					if ( !fs::exists( newPath ) )
						fs::create_directory( newPath );

					newPath /= entry.path().filename();
					fs::rename( entry.path(), newPath );
				}
			}
			else
			{
				fs::rename( movedPath, path / foundFolder );
			}
		}
		catch ( const fs::filesystem_error& error )
		{
			SCION_ERROR( "Failed to move folder and files - {}", error.what() );
		}
		// If the directory is empty, remove it
		if ( fs::exists( movedPath ) && fs::is_empty( movedPath ) )
			fs::remove( movedPath );
	}
}

void ContentDisplay::HandleFileEvent( const Scion::Editor::Events::FileEvent& fileEvent )
{
	if ( fileEvent.sFilepath.empty() || fileEvent.eAction == EFileAction::NoAction )
		return;

	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	if ( !pProjectInfo )
		return;

	// Whatever the action does to the folder, read it again
	m_bRefreshEntries = true;

	try
	{
		switch ( fileEvent.eAction )
		{
		case EFileAction::Delete: {
			fs::path path{ fileEvent.sFilepath };
			if ( IsDefaultProjectPathOrFile( path, *pProjectInfo ) )
			{
				SCION_ERROR( "Failed to delete [{}] - This is a reserved default project folder or file.",
							 path.string() );
				return;
			}

			if ( fs::is_directory( path ) )
			{
				std::unordered_set<std::string> setFilesToCheck;
				// Collect all regular file paths inside the directory before deleting it
				for ( const auto& entry : fs::recursive_directory_iterator( path ) )
				{
					if ( entry.is_regular_file() )
					{
						setFilesToCheck.insert( entry.path().string() );
					}
				}

				// Recursively delete the directory and its contents
				fs::remove_all( path );

				// Remove each file from the asset manager
				for ( const auto& sFilepath : setFilesToCheck )
				{
					if ( !ASSET_MANAGER().DeleteAssetFromPath( sFilepath ) )
					{
						SCION_ERROR( "Failed to remove asset from asset manager. [{}]", sFilepath );
					}
				}
			}
			else if ( fs::is_regular_file( path ) )
			{
				// Remove the file from disk
				if ( fs::remove( path ) )
				{
					// Remove the file from the asset manager
					if ( !ASSET_MANAGER().DeleteAssetFromPath( path.string() ) )
					{
						SCION_ERROR( "Failed to remove asset from asset manager. [{}]", path.string() );
					}
				}
			}
			break;
		}
		case EFileAction::Paste: {
			if ( fs::is_directory( m_CurrentDir ) )
			{
				MoveFolderOrFile( m_sFilepathToAction, m_CurrentDir );
				m_bItemCut = false;
				m_sFilepathToAction.clear();
			}
			break;
		}
		case EFileAction::FileDropped: {
			// No mouse events are sent during an OS level drag on some platforms, so hover is stale there
			const bool bOverWindow{ fileEvent.bHasDropPosition ? IsDropInsideWindow( fileEvent.dropX, fileEvent.dropY )
															   : m_bWindowHovered };
			if ( !bOverWindow || fileEvent.sFilepath.empty() )
				break;

			CopyDroppedFile( fileEvent.sFilepath, m_CurrentDir );

			SCION_LOG( "Dropped file: {}", fileEvent.sFilepath );
			break;
		}
		}
	}
	catch ( const fs::filesystem_error& error )
	{
		SCION_ERROR( "File action failed - {}", error.what() );
	}
}

bool ContentDisplay::IsDropInsideWindow( float x, float y ) const
{
	return m_bWindowBoundsValid && x >= m_WindowMinX && x < m_WindowMaxX && y >= m_WindowMinY && y < m_WindowMaxY;
}

void ContentDisplay::HandleCreateEvent( const Scion::Editor::Events::ContentCreateEvent& createEvent )
{
	if ( createEvent.eAction == EContentCreateAction::NoAction )
		return;

	m_bRefreshEntries = true;

	switch ( createEvent.eAction )
	{
	case EContentCreateAction::Folder: OpenCreateFolderPopup(); break;
	}
}

void ContentDisplay::HandlePopups()
{
	if ( m_eFileAction != EFileAction::NoAction )
	{
		switch ( m_eFileAction )
		{
		case EFileAction::Delete: OpenDeletePopup(); break;
		}
	}

	if ( m_eCreateAction != EContentCreateAction::NoAction )
	{
		switch ( m_eCreateAction )
		{
		case EContentCreateAction::Folder: OpenCreateFolderPopup(); break;
		case EContentCreateAction::LuaClass: OpenCreateLuaClassPopup(); break;
		case EContentCreateAction::LuaStateClass: OpenCreateLuaStateClassPopup(); break;
		case EContentCreateAction::LuaTable: OpenCreateLuaTablePopup(); break;
		case EContentCreateAction::EmptyLuaFile: OpenCreateEmptyLuaFilePopup(); break;
		}
	}
}

void ContentDisplay::OpenDeletePopup()
{
	if ( m_eFileAction != Events::EFileAction::Delete )
		return;

	ImGui::OpenPopup( "Delete" );

	if ( ImGui::BeginPopupModal( "Delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		ImGui::Text( "This cannot be undone. Are you sure?" );
		if ( ImGui::Button( "Ok" ) )
		{
			m_pFileDispatcher->EnqueueEvent(
				FileEvent{ .eAction = EFileAction::Delete, .sFilepath = m_sFilepathToAction } );
			m_sFilepathToAction.clear();
			m_eFileAction = Events::EFileAction::NoAction;
		}
		ImGui::SameLine();
		if ( ImGui::Button( "Cancel" ) )
		{
			m_eFileAction = Events::EFileAction::NoAction;
		}
		ImGui::EndPopup();
	}
}

void ContentDisplay::OpenCreateFolderPopup()
{
	if ( m_eCreateAction != EContentCreateAction::Folder )
		return;

	ImGui::OpenPopup( "Create Folder" );

	if ( ImGui::BeginPopupModal( "Create Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		static std::string newFolderStr{};
		char temp[ 256 ];
		memset( temp, 0, sizeof( temp ) );
#ifdef _WIN32
		strcpy_s( temp, newFolderStr.c_str() );
#else
		strcpy( temp, newFolderStr.c_str() );
#endif
		bool bNameEntered{ false }, bExit{ false };

		ImGui::Text( "folder name" );
		ImGui::SameLine();

		if ( !ImGui::IsAnyItemActive() )
			ImGui::SetKeyboardFocusHere();

		if ( ImGui::InputText( "##folder name", temp, sizeof( temp ), ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			newFolderStr = std::string{ temp };
			bNameEntered = true;
		}
		else if ( ImGui::IsKeyPressed( ImGuiKey_Escape ) )
		{
			bExit = true;
		}

		static std::string errorText{};
		if ( bNameEntered && !newFolderStr.empty() )
		{
			std::string folderPathStr = m_CurrentDir.string() + PATH_SEPARATOR + newFolderStr;
			std::error_code error{};
			if ( !fs::create_directory( fs::path{ folderPathStr }, error ) )
			{
				SCION_ERROR( "Failed to create new folder - {}", error.message() );
				errorText = "Failed to create new folder - " + error.message();
			}
			else
			{
				m_eCreateAction = EContentCreateAction::NoAction;
				m_sFilepathToAction.clear();
				newFolderStr.clear();
				errorText.clear();
				ImGui::CloseCurrentPopup();
			}
		}

		if ( ImGui::Button( "Cancel" ) || bExit )
		{
			m_eCreateAction = EContentCreateAction::NoAction;
			m_sFilepathToAction.clear();
			errorText.clear();
			newFolderStr.clear();
			ImGui::CloseCurrentPopup();
		}

		if ( !errorText.empty() )
		{
			ImGui::TextColoredString( ImVec4{ 1.f, 0.f, 0.f, 1.f }, errorText );
		}

		ImGui::EndPopup();
	}
}

void ContentDisplay::OpenCreateLuaClassPopup()
{
	if ( m_eCreateAction != EContentCreateAction::LuaClass )
		return;

	ImGui::OpenPopup( "Create Lua Class" );

	if ( ImGui::BeginPopupModal( "Create Lua Class", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		char buffer[ 256 ];
		static std::string className{};
		memset( buffer, 0, sizeof( buffer ) );
#ifdef _WIN32
		strcpy_s( buffer, className.c_str() );
#else
		strcpy( buffer, className.c_str() );
#endif
		bool bNameEntered{ false }, bExit{ false };
		ImGui::Text( "Class Name" );
		ImGui::SameLine();

		if ( !ImGui::IsAnyItemActive() )
			ImGui::SetKeyboardFocusHere();

		if ( ImGui::InputText( "##ClassName", buffer, sizeof( buffer ), ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			className = std::string{ buffer };
			bNameEntered = true;
		}
		else if ( ImGui::IsKeyPressed( ImGuiKey_Escape ) )
		{
			bExit = true;
		}

		static std::string errorText{};

		if ( bNameEntered && !className.empty() )
		{
			std::string filename = m_sFilepathToAction + PATH_SEPARATOR + className + ".lua";

			if ( fs::exists( fs::path{ filename } ) )
			{
				SCION_ERROR( "Class file: [{}] already exists at [{}]", className, filename );
				errorText = "Class file: [" + className + "] already exists at [" + filename + "]";
			}
			else
			{
				auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
				std::string sCopyrightNotice{};
				if ( pProjectInfo )
				{
					sCopyrightNotice = pProjectInfo->GetCopyRightNotice();
				}

				LuaSerializer lw{ filename };

				lw.AddBlockComment( !sCopyrightNotice.empty() ? sCopyrightNotice : "Add Copyright notice here." );
				lw.AddWords( className + std::format( " = S2D_Class(\"{}\")", className ) )
					.AddWords( "function " + className + ":Init(params)", true )
					.AddWords( "params = params or {}", true, true )
					.AddWords( "-- TODO: Add necessary params.", true, true )
					.AddWords( "-- EX: self.health = params.health or 10", true, true )
					.AddWords( "end", true );

				errorText.clear();
				className.clear();
				m_eCreateAction = EContentCreateAction::NoAction;
				m_sFilepathToAction.clear();
				ImGui::CloseCurrentPopup();
			}
		}

		if ( ImGui::Button( "Cancel" ) || bExit )
		{
			ImGui::CloseCurrentPopup();
			m_eCreateAction = EContentCreateAction::NoAction;
			className.clear();
			errorText.clear();
			m_sFilepathToAction.clear();
		}

		if ( !errorText.empty() )
		{
			ImGui::TextColoredString( ImVec4{ 1.f, 0.f, 0.f, 1.f }, errorText );
		}

		ImGui::EndPopup();
	}
}

void ContentDisplay::OpenCreateLuaStateClassPopup()
{
	if ( m_eCreateAction != EContentCreateAction::LuaStateClass )
		return;

	ImGui::OpenPopup( "Create Lua State Class" );

	if ( ImGui::BeginPopupModal( "Create Lua State Class", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		static std::string className{};
		static std::string stateName{};

		bool bExit{ false };
		static bool bClassNameEntered{ false };
		static bool bStateNameEntered{ false };
		ImGui::InlineLabel( "Class Name" );

		if ( !ImGui::IsAnyItemActive() )
			ImGui::SetKeyboardFocusHere();

		if ( ImGui::InputText( "##ClassName", &className, ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			bClassNameEntered = true;
		}

		ImGui::InlineLabel( "State Name" );
		if ( ImGui::InputText( "##StateName", &stateName, ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			bStateNameEntered = true;
		}

		if ( ImGui::IsKeyPressed( ImGuiKey_Escape ) )
		{
			bExit = true;
		}

		static std::string errorText{};

		if ( bClassNameEntered && bStateNameEntered && !className.empty() && !stateName.empty() )
		{
			std::string filename = m_sFilepathToAction + PATH_SEPARATOR + className + ".lua";

			if ( fs::exists( fs::path{ filename } ) )
			{
				SCION_ERROR( "Class file: [{}] already exists at [{}]", className, filename );
				errorText = "Class file: [" + className + "] already exists at [" + filename + "]";
			}
			else
			{
				auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
				std::string sCopyrightNotice{};
				if ( pProjectInfo )
				{
					sCopyrightNotice = pProjectInfo->GetCopyRightNotice();
				}

				LuaSerializer lw{ filename };

				lw.AddBlockComment( !sCopyrightNotice.empty() ? sCopyrightNotice : "Add Copyright notice here." );
				lw.AddWords( className + std::format( " = S2D_Class(\"{}\")", className ) )
					.AddWords( "function " + className + ":Init(params)", true )
					.AddWords( "params = params or {}", true, true )
					.AddWords( "-- The state stack must be sent in during state:Create({stack = gStack})", true, true )
					.AddWords( "self.stack = params.stack", true, true )
					.AddWords( std::format( "self.state = State(\"{}\")", stateName ), true, true )
					.AddWords( "self.state:setVariableTable(self)", true, true )
					.AddWords( "self.state:setOnEnter( function() self:OnEnter() end )", true, true )
					.AddWords( "self.state:setOnExit( function() self:OnExit() end )", true, true )
					.AddWords( "self.state:setOnUpdate( function(dt) self:OnUpdate(dt) end )", true, true )
					.AddWords( "self.state:setOnRender( function(dt) self:OnRender(dt) end )", true, true )
					.AddWords( "self.state:setHandleInputs( function() self:HandleInputs() end )", true, true )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:GetState()", className ), true, false )
					.AddWords( "return self.state", true, true )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:OnEnter()", className ), true, false )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:OnExit()", className ), true, false )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:OnUpdate(dt)", className ), true, false )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:OnRender()", className ), true, false )
					.AddWords( "end\n", true, false )
					.AddWords( std::format( "function {}:HandleInputs()", className ), true, false )
					.AddWords( "end\n", true, false );

				errorText.clear();
				className.clear();
				stateName.clear();
				bClassNameEntered = false;
				bStateNameEntered = false;
				m_eCreateAction = EContentCreateAction::NoAction;
				m_sFilepathToAction.clear();
				ImGui::CloseCurrentPopup();
			}
		}

		if ( ImGui::Button( "Cancel" ) || bExit )
		{
			ImGui::CloseCurrentPopup();
			m_eCreateAction = EContentCreateAction::NoAction;
			className.clear();
			errorText.clear();
			m_sFilepathToAction.clear();
		}

		if ( !errorText.empty() )
		{
			ImGui::TextColoredString( ImVec4{ 1.f, 0.f, 0.f, 1.f }, errorText );
		}

		ImGui::EndPopup();
	}
}

void ContentDisplay::OpenCreateLuaTablePopup()
{
	if ( m_eCreateAction != EContentCreateAction::LuaTable )
		return;

	ImGui::OpenPopup( "Create Lua Table" );

	if ( ImGui::BeginPopupModal( "Create Lua Table", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		char buffer[ 256 ];
		static std::string tableName{};
		memset( buffer, 0, sizeof( buffer ) );
#ifdef _WIN32
		strcpy_s( buffer, tableName.c_str() );
#else
		strcpy( buffer, tableName.c_str() );
#endif
		bool bNameEntered{ false }, bExit{ false };
		ImGui::Text( "Table Name" );
		ImGui::SameLine();

		if ( !ImGui::IsAnyItemActive() )
			ImGui::SetKeyboardFocusHere();

		if ( ImGui::InputText( "##TableName", buffer, sizeof( buffer ), ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			tableName = std::string{ buffer };
			bNameEntered = true;
		}
		else if ( ImGui::IsKeyPressed( ImGuiKey_Escape ) )
		{
			bExit = true;
		}

		static std::string errorText{};

		if ( bNameEntered && !tableName.empty() )
		{
			std::string filename = m_sFilepathToAction + PATH_SEPARATOR + tableName + ".lua";

			if ( fs::exists( fs::path{ filename } ) )
			{
				SCION_ERROR( "Table file: [{}] already exists at [{}]", tableName, filename );
				errorText = "Table file: [" + tableName + "] already exists at [" + filename + "]";
			}
			else
			{
				LuaSerializer lw{ filename };

				lw.StartNewTable( tableName ).EndTable().FinishStream();

				errorText.clear();
				tableName.clear();
				m_eCreateAction = EContentCreateAction::NoAction;
				m_sFilepathToAction.clear();
				ImGui::CloseCurrentPopup();
			}
		}

		if ( ImGui::Button( "Cancel" ) || bExit )
		{
			ImGui::CloseCurrentPopup();
			m_eCreateAction = EContentCreateAction::NoAction;
			tableName.clear();
			errorText.clear();
			m_sFilepathToAction.clear();
		}

		if ( !errorText.empty() )
		{
			ImGui::TextColoredString( ImVec4{ 1.f, 0.f, 0.f, 1.f }, errorText );
		}

		ImGui::EndPopup();
	}
}

void ContentDisplay::OpenCreateEmptyLuaFilePopup()
{
	if ( m_eCreateAction != EContentCreateAction::EmptyLuaFile )
		return;

	ImGui::OpenPopup( "Create Lua File" );

	if ( ImGui::BeginPopupModal( "Create Lua File", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
	{
		char buffer[ 256 ];
		static std::string tableName{};
		memset( buffer, 0, sizeof( buffer ) );
#ifdef _WIN32
		strcpy_s( buffer, tableName.c_str() );
#else
		strcpy( buffer, tableName.c_str() );
#endif
		bool bNameEntered{ false }, bExit{ false };
		ImGui::Text( "FileName" );
		ImGui::SameLine();

		if ( !ImGui::IsAnyItemActive() )
			ImGui::SetKeyboardFocusHere();

		if ( ImGui::InputText( "##FileName", buffer, sizeof( buffer ), ImGuiInputTextFlags_EnterReturnsTrue ) )
		{
			tableName = std::string{ buffer };
			bNameEntered = true;
		}
		else if ( ImGui::IsKeyPressed( ImGuiKey_Escape ) )
		{
			bExit = true;
		}

		static std::string errorText{};

		if ( bNameEntered && !tableName.empty() )
		{
			std::string filename = m_sFilepathToAction + PATH_SEPARATOR + tableName + ".lua";

			if ( fs::exists( fs::path{ filename } ) )
			{
				SCION_ERROR( "File: [{}] already exists at [{}]", tableName, filename );
				errorText = "File: [" + tableName + "] already exists at [" + filename + "]";
			}
			else
			{
				LuaSerializer lw{ filename };
				lw.FinishStream();

				errorText.clear();
				tableName.clear();
				m_eCreateAction = EContentCreateAction::NoAction;
				m_sFilepathToAction.clear();
				ImGui::CloseCurrentPopup();
			}
		}

		if ( ImGui::Button( "Cancel" ) || bExit )
		{
			ImGui::CloseCurrentPopup();
			m_eCreateAction = EContentCreateAction::NoAction;
			tableName.clear();
			errorText.clear();
			m_sFilepathToAction.clear();
		}

		if ( !errorText.empty() )
		{
			ImGui::TextColoredString( ImVec4{ 1.f, 0.f, 0.f, 1.f }, errorText );
		}

		ImGui::EndPopup();
	}
}

} // namespace Scion::Editor
