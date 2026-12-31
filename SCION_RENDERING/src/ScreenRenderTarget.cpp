#include "Rendering/Buffers/SceneRenderTarget.h"
#include "Rendering/Utils/GLDebugLabel.h"
#include <Logger/Logger.h>

#include <array>

namespace Scion::Rendering
{
namespace
{
constexpr GLenum SCENE_FORMAT{ GL_RGBA8 };
constexpr GLenum NORMAL_FORMAT{ GL_RGBA8 };
constexpr GLenum LIGHT_FORMAT{ GL_RGBA16F };

// A pixel with no sprite is a flat normal (0, 0, 1) with alpha 0, which the light shader reads as "no normal"
constexpr GLfloat CLEAR_NORMAL[ 4 ]{ 0.5f, 0.5f, 1.f, 0.f };
} // namespace

SceneRenderTarget::~SceneRenderTarget()
{
	Destroy();
}

GLuint SceneRenderTarget::CreateTexture( GLenum format, int width, int height, const char* label )
{
	GLuint texture{ 0 };
	glCreateTextures( GL_TEXTURE_2D, 1, &texture );
	glTextureStorage2D( texture, 1, format, width, height );
	glTextureParameteri( texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	glTextureParameteri( texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	glTextureParameteri( texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTextureParameteri( texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	SetGLLabel( GL_TEXTURE, texture, label );
	return texture;
}

GLuint SceneRenderTarget::CreateFramebuffer( const std::vector<GLuint>& textures, const char* label )
{
	GLuint fbo{ 0 };
	glCreateFramebuffers( 1, &fbo );
	SetGLLabel( GL_FRAMEBUFFER, fbo, label );

	std::vector<GLenum> drawBuffers;
	drawBuffers.reserve( textures.size() );

	for ( GLuint i = 0; i < textures.size(); ++i )
	{
		glNamedFramebufferTexture( fbo, GL_COLOR_ATTACHMENT0 + i, textures[ i ], 0 );
		drawBuffers.push_back( GL_COLOR_ATTACHMENT0 + i );
	}

	glNamedFramebufferDrawBuffers( fbo, static_cast<GLsizei>( drawBuffers.size() ), drawBuffers.data() );

	if ( glCheckNamedFramebufferStatus( fbo, GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
	{
		SCION_ERROR( "Failed to create the framebuffer [{0}]", label );
		glDeleteFramebuffers( 1, &fbo );
		return 0;
	}

	return fbo;
}

bool SceneRenderTarget::Resize( int width, int height, bool bNormals )
{
	if ( IsValid() && width == m_Width && height == m_Height && bNormals == HasNormals() )
		return true;

	Destroy();

	GLint maxSize{ 0 };
	glGetIntegerv( GL_MAX_TEXTURE_SIZE, &maxSize );

	if ( width <= 0 || height <= 0 || width > maxSize || height > maxSize )
	{
		SCION_ERROR( "Cannot create a scene render target of size {0} x {1}", width, height );
		return false;
	}

	m_SceneTextures.push_back( CreateTexture( SCENE_FORMAT, width, height, "SceneColor" ) );

	if ( bNormals )
		m_SceneTextures.push_back( CreateTexture( NORMAL_FORMAT, width, height, "SceneNormals" ) );

	m_LightTexture = CreateTexture( LIGHT_FORMAT, width, height, "SceneLight" );

	m_SceneFbo = CreateFramebuffer( m_SceneTextures, "SceneFramebuffer" );
	m_LightFbo = CreateFramebuffer( { m_LightTexture }, "LightFramebuffer" );

	if ( !IsValid() )
	{
		Destroy();
		return false;
	}

	m_Width = width;
	m_Height = height;
	return true;
}

void SceneRenderTarget::Destroy()
{
	if ( m_SceneFbo != 0 )
		glDeleteFramebuffers( 1, &m_SceneFbo );

	if ( m_LightFbo != 0 )
		glDeleteFramebuffers( 1, &m_LightFbo );

	if ( !m_SceneTextures.empty() )
		glDeleteTextures( static_cast<GLsizei>( m_SceneTextures.size() ), m_SceneTextures.data() );

	if ( m_LightTexture != 0 )
		glDeleteTextures( 1, &m_LightTexture );

	m_SceneTextures.clear();
	m_LightTexture = 0;
	m_SceneFbo = 0;
	m_LightFbo = 0;
	m_Width = 0;
	m_Height = 0;
}

void SceneRenderTarget::BindScene() const
{
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, m_SceneFbo );
	glViewport( 0, 0, m_Width, m_Height );
}

void SceneRenderTarget::BindLight() const
{
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, m_LightFbo );
	glViewport( 0, 0, m_Width, m_Height );
}

void SceneRenderTarget::ClearScene() const
{
	constexpr GLfloat clear[ 4 ]{ 0.f, 0.f, 0.f, 0.f };

	glClearNamedFramebufferfv( m_SceneFbo, GL_COLOR, 0, clear );

	if ( HasNormals() )
		glClearNamedFramebufferfv( m_SceneFbo, GL_COLOR, 1, CLEAR_NORMAL );
}

void SceneRenderTarget::ClearLight( const glm::vec3& ambient ) const
{
	const GLfloat clear[ 4 ]{ ambient.r, ambient.g, ambient.b, 1.f };
	glClearNamedFramebufferfv( m_LightFbo, GL_COLOR, 0, clear );
}

void SceneRenderTarget::BindTextures( GLuint sceneUnit, GLuint lightUnit ) const
{
	glBindTextureUnit( sceneUnit, GetSceneTexture() );
	glBindTextureUnit( lightUnit, m_LightTexture );
}

void SceneRenderTarget::BindNormals( GLuint normalUnit ) const
{
	if ( HasNormals() )
		glBindTextureUnit( normalUnit, m_SceneTextures[ 1 ] );
}

size_t SceneRenderTarget::GetTextureBytes() const
{
	const size_t pixels = static_cast<size_t>( m_Width ) * static_cast<size_t>( m_Height );
	// RGBA8 is 4 bytes per pixel, RGBA16F is 8
	return pixels * ( 4 + ( HasNormals() ? 4 : 0 ) + 8 );
}

} // namespace Scion::Rendering
