#pragma once
#include <glad/glad.h>

#include <array>

namespace Scion::Rendering
{
// Remembers the GL state the lighting passes change so it can be put back afterwards
class GLStateScope
{
  public:
	// Texture units the lighting passes and the sprite batches bind to
	static constexpr GLuint TEXTURE_UNITS{ 3 };

	void Capture()
	{
		glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &m_DrawFramebuffer );
		glGetIntegerv( GL_VIEWPORT, m_Viewport.data() );
		glGetIntegerv( GL_CURRENT_PROGRAM, &m_Program );
		glGetIntegerv( GL_BLEND_SRC_RGB, &m_SrcRGB );
		glGetIntegerv( GL_BLEND_DST_RGB, &m_DstRGB );
		glGetIntegerv( GL_BLEND_SRC_ALPHA, &m_SrcAlpha );
		glGetIntegerv( GL_BLEND_DST_ALPHA, &m_DstAlpha );
		glGetIntegerv( GL_BLEND_EQUATION_RGB, &m_EquationRGB );
		glGetIntegerv( GL_BLEND_EQUATION_ALPHA, &m_EquationAlpha );
		glGetBooleanv( GL_COLOR_WRITEMASK, m_ColorMask.data() );

		for ( GLuint unit = 0; unit < TEXTURE_UNITS; ++unit )
			glGetIntegeri_v( GL_TEXTURE_BINDING_2D, unit, &m_Textures[ unit ] );

		m_bBlend = glIsEnabled( GL_BLEND ) == GL_TRUE;
		m_bScissor = glIsEnabled( GL_SCISSOR_TEST ) == GL_TRUE;
		m_bDepth = glIsEnabled( GL_DEPTH_TEST ) == GL_TRUE;
		m_bStencil = glIsEnabled( GL_STENCIL_TEST ) == GL_TRUE;
		m_bCull = glIsEnabled( GL_CULL_FACE ) == GL_TRUE;
	}

	// The state the offscreen passes need, whatever the caller left behind
	static void SetOffscreenState()
	{
		glDisable( GL_SCISSOR_TEST );
		glDisable( GL_DEPTH_TEST );
		glDisable( GL_STENCIL_TEST );
		glDisable( GL_CULL_FACE );
		glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
		glBlendEquation( GL_FUNC_ADD );
	}

	// Framebuffer, viewport, scissor and color mask, so the composite is clipped like a direct draw
	void RestoreTarget() const
	{
		glBindFramebuffer( GL_DRAW_FRAMEBUFFER, static_cast<GLuint>( m_DrawFramebuffer ) );
		glViewport( m_Viewport[ 0 ], m_Viewport[ 1 ], m_Viewport[ 2 ], m_Viewport[ 3 ] );
		SetEnabled( GL_SCISSOR_TEST, m_bScissor );
		glColorMask( m_ColorMask[ 0 ], m_ColorMask[ 1 ], m_ColorMask[ 2 ], m_ColorMask[ 3 ] );
	}

	void Restore() const
	{
		RestoreTarget();
		glUseProgram( static_cast<GLuint>( m_Program ) );
		glBlendFuncSeparate( static_cast<GLenum>( m_SrcRGB ),
							 static_cast<GLenum>( m_DstRGB ),
							 static_cast<GLenum>( m_SrcAlpha ),
							 static_cast<GLenum>( m_DstAlpha ) );
		glBlendEquationSeparate( static_cast<GLenum>( m_EquationRGB ), static_cast<GLenum>( m_EquationAlpha ) );

		for ( GLuint unit = 0; unit < TEXTURE_UNITS; ++unit )
			glBindTextureUnit( unit, static_cast<GLuint>( m_Textures[ unit ] ) );

		SetEnabled( GL_BLEND, m_bBlend );
		SetEnabled( GL_DEPTH_TEST, m_bDepth );
		SetEnabled( GL_STENCIL_TEST, m_bStencil );
		SetEnabled( GL_CULL_FACE, m_bCull );
	}

	[[nodiscard]] int X() const { return m_Viewport[ 0 ]; }
	[[nodiscard]] int Y() const { return m_Viewport[ 1 ]; }
	[[nodiscard]] int Width() const { return m_Viewport[ 2 ]; }
	[[nodiscard]] int Height() const { return m_Viewport[ 3 ]; }

  private:
	static void SetEnabled( GLenum capability, bool bEnabled )
	{
		if ( bEnabled )
			glEnable( capability );
		else
			glDisable( capability );
	}

  private:
	std::array<GLint, 4> m_Viewport{};
	std::array<GLint, TEXTURE_UNITS> m_Textures{};
	std::array<GLboolean, 4> m_ColorMask{ GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
	GLint m_DrawFramebuffer{ 0 };
	GLint m_Program{ 0 };
	GLint m_SrcRGB{ GL_SRC_ALPHA };
	GLint m_DstRGB{ GL_ONE_MINUS_SRC_ALPHA };
	GLint m_SrcAlpha{ GL_SRC_ALPHA };
	GLint m_DstAlpha{ GL_ONE_MINUS_SRC_ALPHA };
	GLint m_EquationRGB{ GL_FUNC_ADD };
	GLint m_EquationAlpha{ GL_FUNC_ADD };
	bool m_bBlend{ false };
	bool m_bScissor{ false };
	bool m_bDepth{ false };
	bool m_bStencil{ false };
	bool m_bCull{ false };
};
} // namespace Scion::Rendering
