#include "Rendering/Utils/GLContextInfo.h"
#include <glad/glad.h>
#include <Logger/Logger.h>
#include <format>

namespace Scion::Rendering
{
bool ValidateGLContext( std::string& sError )
{
	const auto* pVersion = reinterpret_cast<const char*>( glGetString( GL_VERSION ) );
	const auto* pRenderer = reinterpret_cast<const char*>( glGetString( GL_RENDERER ) );

	SCION_LOG( "OpenGL version: {}", pVersion ? pVersion : "unknown" );
	SCION_LOG( "OpenGL renderer: {}", pRenderer ? pRenderer : "unknown" );

	GLint major{ 0 };
	GLint minor{ 0 };
	glGetIntegerv( GL_MAJOR_VERSION, &major );
	glGetIntegerv( GL_MINOR_VERSION, &minor );

	const bool bSupported =
		major > SCION_GL_VERSION_MAJOR || ( major == SCION_GL_VERSION_MAJOR && minor >= SCION_GL_VERSION_MINOR );

	if ( !bSupported )
	{
		sError = std::format( "Scion2D requires OpenGL {}.{} or newer.\nThis system reports OpenGL {}.{} ({}).\n"
							  "Please update your graphics driver.",
							  SCION_GL_VERSION_MAJOR,
							  SCION_GL_VERSION_MINOR,
							  major,
							  minor,
							  pRenderer ? pRenderer : "unknown renderer" );
	}

	return bSupported;
}

std::string GLContextCreationErrorMessage()
{
	return std::format( "Failed to create an OpenGL {}.{} core context.\n"
						"Scion2D requires OpenGL {}.{} or newer. Please update your graphics driver.",
						SCION_GL_VERSION_MAJOR,
						SCION_GL_VERSION_MINOR,
						SCION_GL_VERSION_MAJOR,
						SCION_GL_VERSION_MINOR );
}
} // namespace Scion::Rendering
