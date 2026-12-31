#include "Rendering/Core/FullscreenTriangle.h"
#include "Rendering/Utils/GLDebugLabel.h"

namespace Scion::Rendering
{
FullscreenTriangle::FullscreenTriangle()
{
	glCreateVertexArrays( 1, &m_VAO );
	SetGLLabel( GL_VERTEX_ARRAY, m_VAO, "FullscreenTriangleVAO" );
}

FullscreenTriangle::~FullscreenTriangle()
{
	if ( m_VAO != 0 )
		glDeleteVertexArrays( 1, &m_VAO );
}

void FullscreenTriangle::Draw() const
{
	GLint previousVAO{ 0 };
	glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &previousVAO );

	glBindVertexArray( m_VAO );
	glDrawArrays( GL_TRIANGLES, 0, 3 );
	glBindVertexArray( static_cast<GLuint>( previousVAO ) );
}

} // namespace Scion::Rendering
