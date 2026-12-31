#include "Rendering/Core/LightBatchRenderer.h"
#include "Rendering/Essentials/Shader.h"
#include "Rendering/Utils/GLDebugLabel.h"

#include <algorithm>

namespace Scion::Rendering
{
LightBatchRenderer::LightBatchRenderer()
{
	glCreateVertexArrays( 1, &m_VAO );
	glCreateBuffers( 1, &m_InstanceBuffer );
	SetGLLabel( GL_VERTEX_ARRAY, m_VAO, "LightBatchVAO" );
	SetGLLabel( GL_BUFFER, m_InstanceBuffer, "LightInstanceBuffer" );

	glVertexArrayVertexBuffer( m_VAO, 0, m_InstanceBuffer, 0, sizeof( LightInstance ) );
	glVertexArrayBindingDivisor( m_VAO, 0, 1 );

	for ( GLuint attribute = 0; attribute < 3; ++attribute )
	{
		glEnableVertexArrayAttrib( m_VAO, attribute );
		glVertexArrayAttribFormat( m_VAO, attribute, 4, GL_FLOAT, GL_FALSE, attribute * sizeof( glm::vec4 ) );
		glVertexArrayAttribBinding( m_VAO, attribute, 0 );
	}

	SetCapacity( 1 );
}

LightBatchRenderer::~LightBatchRenderer()
{
	if ( m_InstanceBuffer != 0 )
		glDeleteBuffers( 1, &m_InstanceBuffer );

	if ( m_VAO != 0 )
		glDeleteVertexArrays( 1, &m_VAO );
}

void LightBatchRenderer::SetCapacity( size_t maxLights )
{
	maxLights = std::max<size_t>( maxLights, 1 );

	if ( maxLights == m_Capacity )
		return;

	glNamedBufferData(
		m_InstanceBuffer, static_cast<GLsizeiptr>( maxLights * sizeof( LightInstance ) ), nullptr, GL_STREAM_DRAW );
	m_Capacity = maxLights;
}

size_t LightBatchRenderer::Render( const Shader& shader, std::span<const LightInstance> lights )
{
	const size_t count = std::min( lights.size(), m_Capacity );
	if ( count == 0 )
		return 0;

	glInvalidateBufferData( m_InstanceBuffer );
	glNamedBufferSubData(
		m_InstanceBuffer, 0, static_cast<GLsizeiptr>( count * sizeof( LightInstance ) ), lights.data() );

	// Every light adds to what the light buffer holds. The ambient is already in it.
	glEnable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ONE );

	GLint previousVAO{ 0 };
	glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &previousVAO );

	shader.Enable();
	glBindVertexArray( m_VAO );
	glDrawArraysInstanced( GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>( count ) );
	glBindVertexArray( static_cast<GLuint>( previousVAO ) );
	shader.Disable();

	return count;
}

} // namespace Scion::Rendering
