#include "Rendering/Buffers/UniformBufferManager.h"
#include "Rendering/Core/Camera2D.h"
#include "Rendering/Utils/GLDebugLabel.h"

#include <cstring>

namespace Scion::Rendering
{
UniformBufferManager::UniformBufferManager()
	: m_CameraUBO{ 0 }
	, m_FrameUBO{ 0 }
	, m_LastCamera{ MakeCameraBlock( glm::mat4{ 1.f }, 0, 0 ) }
	, m_bHasCamera{ false }
{
	const FrameBlock frame = MakeFrameBlock( glm::vec3{ 1.f }, false, false, 0.f );

	glCreateBuffers( 1, &m_CameraUBO );
	glNamedBufferStorage( m_CameraUBO, sizeof( CameraBlock ), &m_LastCamera, GL_DYNAMIC_STORAGE_BIT );
	glBindBufferBase( GL_UNIFORM_BUFFER, UBO_BINDING_CAMERA, m_CameraUBO );
	SetGLLabel( GL_BUFFER, m_CameraUBO, "CameraBlock" );

	glCreateBuffers( 1, &m_FrameUBO );
	glNamedBufferStorage( m_FrameUBO, sizeof( FrameBlock ), &frame, GL_DYNAMIC_STORAGE_BIT );
	glBindBufferBase( GL_UNIFORM_BUFFER, UBO_BINDING_FRAME, m_FrameUBO );
	SetGLLabel( GL_BUFFER, m_FrameUBO, "FrameBlock" );
}

UniformBufferManager::~UniformBufferManager()
{
	if ( m_CameraUBO )
		glDeleteBuffers( 1, &m_CameraUBO );

	if ( m_FrameUBO )
		glDeleteBuffers( 1, &m_FrameUBO );
}

void UniformBufferManager::SetCamera( const Camera2D& camera )
{
	SetCamera( camera.GetCameraMatrix(), camera.GetWidth(), camera.GetHeight() );
}

void UniformBufferManager::SetCamera( const glm::mat4& projection, int width, int height )
{
	const CameraBlock block = MakeCameraBlock( projection, width, height );

	if ( m_bHasCamera && std::memcmp( &block, &m_LastCamera, sizeof( CameraBlock ) ) == 0 )
		return;

	glNamedBufferSubData( m_CameraUBO, 0, sizeof( CameraBlock ), &block );
	m_LastCamera = block;
	m_bHasCamera = true;
}

void UniformBufferManager::SetFrame( const glm::vec3& ambient, bool bLightingEnabled, bool bNormalMapsEnabled,
									 float timeInSeconds )
{
	const FrameBlock block = MakeFrameBlock( ambient, bLightingEnabled, bNormalMapsEnabled, timeInSeconds );
	glNamedBufferSubData( m_FrameUBO, 0, sizeof( FrameBlock ), &block );
}
} // namespace Scion::Rendering
