#include "Rendering/Essentials/PickingTexture.h"
#include "Rendering/Utils/GLDebugLabel.h"
#include "Logger/Logger.h"
#include <entt/entt.hpp>

namespace Scion::Rendering
{
PickingTexture::PickingTexture()
	: PickingTexture( 640, 480 )
{
}

PickingTexture::PickingTexture( int width, int height )
	: m_TextureID{ 0 }
	, m_FBO{ 0 }
	, m_DepthTexture{ 0 }
	, m_Width{ width }
	, m_Height{ height }
	, m_bShouldResize{ false }
{
	if ( !Init( width, height ) )
	{
		SCION_ASSERT( false && "Failed to create picking texture." );
		SCION_ERROR( "Failed to create picking texture." );
		// Should this throw??
	}
}

PickingTexture::~PickingTexture()
{
	CleanUp();
}

void PickingTexture::Bind()
{
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, m_FBO );
}

void PickingTexture::Unbind()
{
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, 0 );
}

void PickingTexture::Resize( int width, int height )
{
	m_Width = width;
	m_Height = height;
	m_bShouldResize = true;
}

void PickingTexture::CheckResize()
{
	if ( !m_bShouldResize )
		return;

	CleanUp();

	Init( m_Width, m_Height );
	m_bShouldResize = false;
}

uint32_t PickingTexture::ReadPixel( int x, int y ) const
{
	glNamedFramebufferReadBuffer( m_FBO, GL_COLOR_ATTACHMENT0 );
	glBindFramebuffer( GL_READ_FRAMEBUFFER, m_FBO );

	uint32_t pixelData{ static_cast<uint32_t>( entt::null ) };
	glReadPixels( x, m_Height - 1 - y, 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, &pixelData );

	glBindFramebuffer( GL_READ_FRAMEBUFFER, 0 );
	glNamedFramebufferReadBuffer( m_FBO, GL_NONE );

	return pixelData;
}

bool PickingTexture::Init( int width, int height )
{
	glCreateFramebuffers( 1, &m_FBO );
	SetGLLabel( GL_FRAMEBUFFER, m_FBO, "PickingFramebuffer" );

	// Color attachment holding the entity ids
	glCreateTextures( GL_TEXTURE_2D, 1, &m_TextureID );
	SetGLLabel( GL_TEXTURE, m_TextureID, "PickingColor" );
	glTextureStorage2D( m_TextureID, 1, GL_R32UI, width, height );

	glTextureParameteri( m_TextureID, GL_TEXTURE_WRAP_S, GL_REPEAT );
	glTextureParameteri( m_TextureID, GL_TEXTURE_WRAP_T, GL_REPEAT );
	glTextureParameteri( m_TextureID, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	glTextureParameteri( m_TextureID, GL_TEXTURE_MIN_FILTER, GL_NEAREST );

	glNamedFramebufferTexture( m_FBO, GL_COLOR_ATTACHMENT0, m_TextureID, 0 );

	// Depth attachment
	glCreateTextures( GL_TEXTURE_2D, 1, &m_DepthTexture );
	SetGLLabel( GL_TEXTURE, m_DepthTexture, "PickingDepth" );
	glTextureStorage2D( m_DepthTexture, 1, GL_DEPTH_COMPONENT24, width, height );
	glTextureParameteri( m_DepthTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	glTextureParameteri( m_DepthTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST );

	glNamedFramebufferTexture( m_FBO, GL_DEPTH_ATTACHMENT, m_DepthTexture, 0 );

	// Disable the reading
	glNamedFramebufferReadBuffer( m_FBO, GL_NONE );
	glNamedFramebufferDrawBuffer( m_FBO, GL_COLOR_ATTACHMENT0 );

	if ( glCheckNamedFramebufferStatus( m_FBO, GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
	{
		std::string error = std::to_string( glGetError() );
		SCION_ERROR( "Failed to create a OpenGL frame buffer - {}", error );
		assert( false && "Failed to create an OpenGL frame buffer" );
		return false;
	}

	return true;
}

void PickingTexture::CleanUp()
{
	if ( m_FBO > 0 )
	{
		glDeleteFramebuffers( 1, &m_FBO );
		m_FBO = 0;
	}

	if ( m_TextureID > 0 )
	{
		glDeleteTextures( 1, &m_TextureID );
		m_TextureID = 0;
	}

	if ( m_DepthTexture > 0 )
	{
		glDeleteTextures( 1, &m_DepthTexture );
		m_DepthTexture = 0;
	}
}
} // namespace Scion::Rendering
