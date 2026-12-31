#pragma once
#include <glad/glad.h>
#include <string_view>

namespace Scion::Rendering
{
// Names an OpenGL object so it shows up readable in RenderDoc and the debug output
inline void SetGLLabel( GLenum identifier, GLuint name, std::string_view label )
{
	if ( name == 0 || label.empty() )
		return;

	// The spec limits labels to GL_MAX_LABEL_LENGTH - 1 chars (at least 255). Keep the tail so file names survive.
	constexpr size_t MAX_LABEL = 255;
	if ( label.size() > MAX_LABEL )
		label.remove_prefix( label.size() - MAX_LABEL );

	glObjectLabel( identifier, name, static_cast<GLsizei>( label.size() ), label.data() );
}
} // namespace Scion::Rendering
