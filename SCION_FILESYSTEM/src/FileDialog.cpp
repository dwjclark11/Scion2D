#include "ScionFilesystem/Dialogs/FileDialog.h"
#include "Logger/Logger.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <filesystem>
#include <string_view>

namespace fs = std::filesystem;

namespace Scion::Filesystem
{
namespace
{
struct DialogResult
{
	std::atomic<bool> bDone{ false };
	std::string sPath{};
	std::string sError{};
};

// SDL may call this from another thread, the waiting thread reads the result after bDone is set
void SDLCALL OnDialogClosed( void* pUserData, const char* const* fileList, int )
{
	auto* pResult = static_cast<DialogResult*>( pUserData );

	if ( !fileList )
	{
		pResult->sError = SDL_GetError();
	}
	else if ( *fileList )
	{
		pResult->sPath = *fileList;
	}

	pResult->bDone.store( true, std::memory_order_release );
}

// Turns { "*.png", "*.jpg" } into the "png;jpg" pattern SDL expects
std::string BuildPattern( const std::vector<const char*>& filters )
{
	std::string sPattern{};
	for ( const char* pFilter : filters )
	{
		std::string_view sFilter{ pFilter ? pFilter : "" };
		if ( sFilter == "*" || sFilter == "*.*" )
			return "*";

		if ( sFilter.starts_with( "*." ) )
			sFilter.remove_prefix( 2 );
		else if ( sFilter.starts_with( '.' ) )
			sFilter.remove_prefix( 1 );

		if ( sFilter.empty() )
			continue;

		if ( !sPattern.empty() )
			sPattern += ';';

		sPattern += sFilter;
	}

	return sPattern;
}

// SDL treats a location without a trailing separator as folder plus default file name
std::string BuildLocation( const std::string& sDefaultPath )
{
	if ( sDefaultPath.empty() )
		return {};

	std::error_code ec;
	if ( fs::is_directory( sDefaultPath, ec ) )
		return ( fs::path{ sDefaultPath } / "" ).string();

	return sDefaultPath;
}

// Blocks until the dialog closes, but keeps pumping events so the OS does not flag the window as unresponsive
std::string RunDialog( SDL_FileDialogType eType, const std::string& sTitle, const std::string& sDefaultPath,
					   const std::vector<const char*>& filters, const std::string& sFilterDesc )
{
	const std::string sPattern{ eType == SDL_FILEDIALOG_OPENFOLDER ? std::string{} : BuildPattern( filters ) };
	const std::string sFilterName{ sFilterDesc.empty() ? "Supported Files" : sFilterDesc };
	const std::string sLocation{ BuildLocation( sDefaultPath ) };
	const SDL_DialogFileFilter filter{ sFilterName.c_str(), sPattern.c_str() };

	DialogResult result{};

	const SDL_PropertiesID props{ SDL_CreateProperties() };
	SDL_SetStringProperty( props, SDL_PROP_FILE_DIALOG_TITLE_STRING, sTitle.c_str() );
	SDL_SetBooleanProperty( props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, false );
	SDL_SetPointerProperty( props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, SDL_GL_GetCurrentWindow() );

	if ( !sLocation.empty() )
	{
		SDL_SetStringProperty( props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, sLocation.c_str() );
	}

	if ( !sPattern.empty() )
	{
		SDL_SetPointerProperty(
			props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>( &filter ) );
		SDL_SetNumberProperty( props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1 );
	}

	SDL_ShowFileDialogWithProperties( eType, OnDialogClosed, &result, props );

	while ( !result.bDone.load( std::memory_order_acquire ) )
	{
		SDL_PumpEvents();
		SDL_Delay( 10 );
	}

	SDL_DestroyProperties( props );

	if ( !result.sError.empty() )
	{
		SCION_ERROR( "File dialog failed: {}", result.sError );
	}

	return result.sPath;
}
} // namespace

std::string FileDialog::OpenFileDialog( const std::string& sTitle, const std::string& sDefaultPath,
										const std::vector<const char*>& filters, const std::string& sFilterDesc )
{
	return RunDialog( SDL_FILEDIALOG_OPENFILE, sTitle, sDefaultPath, filters, sFilterDesc );
}

std::string FileDialog::SaveFileDialog( const std::string& sTitle, const std::string& sDefaultPath,
										const std::vector<const char*>& filters, const std::string& sFilterDesc )
{
	return RunDialog( SDL_FILEDIALOG_SAVEFILE, sTitle, sDefaultPath, filters, sFilterDesc );
}

std::string FileDialog::SelectFolderDialog( const std::string& sTitle, const std::string& sDefaultPath )
{
	return RunDialog( SDL_FILEDIALOG_OPENFOLDER, sTitle, sDefaultPath, {}, {} );
}
} // namespace Scion::Filesystem
