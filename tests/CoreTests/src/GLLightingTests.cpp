#include <gtest/gtest.h>

#include "Core/CoreUtilities/EngineShaders.h"
#include "Core/ECS/Registry.h"
#include "Core/Systems/LightingPipeline.h"

#include <Rendering/Buffers/UniformBufferManager.h>
#include <Rendering/Core/BatchRenderer.h>
#include <Rendering/Core/Camera2D.h>
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/ShaderLoader.h>
#include <Rendering/Utils/GLContextInfo.h>

#include <SDL3/SDL.h>
#include <glad/glad.h>

#include <array>
#include <memory>

using namespace Scion::Core::Shaders;
using namespace Scion::Core::Systems;
using namespace Scion::Rendering;

namespace
{
constexpr int SIZE{ 64 };

// Runs against a real driver. Skipped on machines that cannot create the context.
class GLLightingTest : public ::testing::Test
{
  protected:
	static void SetUpTestSuite()
	{
		if ( !SDL_Init( SDL_INIT_VIDEO ) )
			return;

		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, SCION_GL_VERSION_MAJOR );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, SCION_GL_VERSION_MINOR );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE );

		s_pWindow = SDL_CreateWindow( "GLTests", SIZE, SIZE, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN );
		if ( !s_pWindow )
			return;

		s_Context = SDL_GL_CreateContext( s_pWindow );
		s_bReady = s_Context && gladLoadGLLoader( (GLADloadproc)SDL_GL_GetProcAddress );
	}

	static void TearDownTestSuite()
	{
		if ( s_Context )
			SDL_GL_DestroyContext( s_Context );

		if ( s_pWindow )
			SDL_DestroyWindow( s_pWindow );

		SDL_Quit();
		s_Context = nullptr;
		s_pWindow = nullptr;
		s_bReady = false;
	}

	void SetUp() override
	{
		if ( !s_bReady )
			GTEST_SKIP() << "No OpenGL context available";

		// An offscreen destination, a hidden window has no reliable pixels
		glCreateTextures( GL_TEXTURE_2D, 1, &m_Color );
		glTextureStorage2D( m_Color, 1, GL_RGBA8, SIZE, SIZE );
		glCreateFramebuffers( 1, &m_Fbo );
		glNamedFramebufferTexture( m_Fbo, GL_COLOR_ATTACHMENT0, m_Color, 0 );
		glBindFramebuffer( GL_FRAMEBUFFER, m_Fbo );
		glViewport( 0, 0, SIZE, SIZE );

		constexpr GLfloat black[ 4 ]{ 0.f, 0.f, 0.f, 1.f };
		glClearNamedFramebufferfv( m_Fbo, GL_COLOR, 0, black );
	}

	void TearDown() override
	{
		if ( !s_bReady )
			return;

		glDisable( GL_SCISSOR_TEST );
		glDisable( GL_DEPTH_TEST );
		glDepthFunc( GL_LESS );
		glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
		glBlendEquation( GL_FUNC_ADD );
		glBindFramebuffer( GL_FRAMEBUFFER, 0 );
		glDeleteFramebuffers( 1, &m_Fbo );
		glDeleteTextures( 1, &m_Color );
	}

	std::array<GLubyte, 4> Pixel( int x, int y ) const
	{
		std::array<GLubyte, 4> pixel{};
		glNamedFramebufferReadBuffer( m_Fbo, GL_COLOR_ATTACHMENT0 );
		glBindFramebuffer( GL_READ_FRAMEBUFFER, m_Fbo );
		glReadPixels( x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data() );
		return pixel;
	}

	static GLuint SolidTexture( GLubyte r, GLubyte g, GLubyte b )
	{
		const GLubyte pixel[ 4 ]{ r, g, b, 255 };
		GLuint texture{ 0 };
		glCreateTextures( GL_TEXTURE_2D, 1, &texture );
		glTextureStorage2D( texture, 1, GL_RGBA8, 1, 1 );
		glTextureSubImage2D( texture, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel );
		glTextureParameteri( texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		glTextureParameteri( texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
		return texture;
	}

	// Draws one white sprite over the whole view through the lighting pipeline
	static bool DrawLit( LightingPipeline& pipeline, const SceneLighting& lighting, Shader& shader,
						 const Camera2D& camera, GLuint normalTexture = 0, const glm::mat4& model = glm::mat4{ 1.f } )
	{
		UniformBufferManager uniforms;
		SpriteBatchRenderer batch;
		const GLuint white = SolidTexture( 255, 255, 255 );

		bool bActive{ false };
		{
			auto pass = pipeline.BeginScenePass( lighting );
			bActive = pass.IsActive();

			shader.Enable();
			uniforms.SetCamera( camera );
			batch.Begin();
			batch.AddSprite( glm::vec4{ 0.f, 0.f, SIZE, SIZE },
							 glm::vec4{ 0.f, 0.f, 1.f, 1.f },
							 white,
							 0,
							 model,
							 Color{ .r = 255, .g = 255, .b = 255, .a = 255 },
							 normalTexture );
			batch.End();
			batch.Render();
			shader.Disable();
		}

		glDeleteTextures( 1, &white );
		return bActive;
	}

	static inline SDL_Window* s_pWindow{ nullptr };
	static inline SDL_GLContext s_Context{ nullptr };
	static inline bool s_bReady{ false };
	GLuint m_Fbo{ 0 };
	GLuint m_Color{ 0 };
};

TEST_F( GLLightingTest, EveryEngineShaderCompilesAndLinks )
{
	const std::string normalsFrag = WithDefine( basicShaderFrag, "USE_NORMALS" );
	const std::array<std::pair<const char*, const char*>, 8> programs{ {
		{ basicShaderVert, basicShaderFrag },
		{ basicShaderVert, normalsFrag.c_str() },
		{ circleShaderVert, circleShaderFrag },
		{ fontShaderVert, fontShaderFrag },
		{ colorShaderVert, colorShaderFrag },
		{ pickingShaderVert, pickingShaderFrag },
		{ lightShaderVert, lightShaderFrag },
		{ compositeShaderVert, compositeShaderFrag },
	} };

	for ( const auto& [ vert, frag ] : programs )
		EXPECT_NE( ShaderLoader::CreateFromMemory( vert, frag ), nullptr ) << frag;
}

TEST_F( GLLightingTest, LitPassIgnoresHostileStateAndRestoresIt )
{
	auto pShader = ShaderLoader::CreateFromMemory( basicShaderVert, basicShaderFrag );
	ASSERT_NE( pShader, nullptr );

	Camera2D camera{ SIZE, SIZE };
	camera.Update();
	Scion::Core::ECS::Registry registry;
	LightingPipeline pipeline;
	const SceneLighting lighting{
		.pRegistry = &registry, .pCamera = &camera, .ambient = glm::vec3{ 0.5f }, .bEnabled = true };

	// The scissor clips the composite to the left half. The rest would break the offscreen passes if it leaked.
	glEnable( GL_SCISSOR_TEST );
	glScissor( 0, 0, SIZE / 2, SIZE );
	glEnable( GL_DEPTH_TEST );
	glDepthFunc( GL_NEVER );
	glBlendEquation( GL_FUNC_REVERSE_SUBTRACT );

	ASSERT_TRUE( DrawLit( pipeline, lighting, *pShader, camera ) );

	GLint value{ 0 };
	glGetIntegerv( GL_BLEND_EQUATION_RGB, &value );
	EXPECT_EQ( value, GL_FUNC_REVERSE_SUBTRACT );
	glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &value );
	EXPECT_EQ( static_cast<GLuint>( value ), m_Fbo );
	EXPECT_TRUE( glIsEnabled( GL_SCISSOR_TEST ) );
	EXPECT_TRUE( glIsEnabled( GL_DEPTH_TEST ) );
	EXPECT_EQ( glGetError(), static_cast<GLenum>( GL_NO_ERROR ) );

	glDisable( GL_SCISSOR_TEST );
	EXPECT_NEAR( Pixel( SIZE / 4, SIZE / 2 )[ 0 ], 128, 1 );
	EXPECT_EQ( Pixel( SIZE * 3 / 4, SIZE / 2 )[ 0 ], 0 );
}

TEST_F( GLLightingTest, InactiveFrameClearsStats )
{
	Camera2D camera{ SIZE, SIZE };
	camera.Update();
	Scion::Core::ECS::Registry registry;
	LightingPipeline pipeline;
	SceneLighting lighting{ .pRegistry = &registry, .pCamera = &camera, .bEnabled = true };

	{
		auto pass = pipeline.BeginScenePass( lighting );
	}
	ASSERT_GT( pipeline.GetStats().targetBytes, 0u );

	lighting.bEnabled = false;
	{
		auto pass = pipeline.BeginScenePass( lighting );
	}

	EXPECT_FALSE( pipeline.GetStats().bActive );
	EXPECT_EQ( pipeline.GetStats().targetBytes, 0u );
	EXPECT_EQ( pipeline.GetStats().frames, 2u );
}

TEST_F( GLLightingTest, NormalsFollowTheSpriteRotationAndFlip )
{
	const std::string frag = WithDefine( basicShaderFrag, "USE_NORMALS" );
	auto pShader = ShaderLoader::CreateFromMemory( basicShaderVert, frag.c_str() );
	ASSERT_NE( pShader, nullptr );

	Camera2D camera{ SIZE, SIZE };
	camera.Update();
	Scion::Core::ECS::Registry registry;
	LightingPipeline pipeline;
	pipeline.SetShowNormals( true );
	const SceneLighting lighting{ .pRegistry = &registry, .pCamera = &camera, .bEnabled = true, .bNormalMaps = true };

	// Points right and a little up in texture space
	const GLuint normal = SolidTexture( 218, 166, 218 );

	const auto check = [ & ]( const glm::mat4& model, int red, int green ) {
		ASSERT_TRUE( DrawLit( pipeline, lighting, *pShader, camera, normal, model ) );
		const auto pixel = Pixel( SIZE / 2 + 3, SIZE / 2 + 7 );
		EXPECT_NEAR( pixel[ 0 ], red, 2 );
		EXPECT_NEAR( pixel[ 1 ], green, 2 );
		EXPECT_NEAR( pixel[ 2 ], 218, 2 );
	};

	// Unrotated passes through unchanged
	check( glm::mat4{ 1.f }, 218, 166 );

	// Mirrored on x about the view center
	glm::mat4 flipX{ 1.f };
	flipX[ 0 ][ 0 ] = -1.f;
	flipX[ 3 ][ 0 ] = static_cast<float>( SIZE );
	check( flipX, 38, 166 );

	// Turned 180 degrees about the view center
	glm::mat4 turn{ 1.f };
	turn[ 0 ][ 0 ] = -1.f;
	turn[ 1 ][ 1 ] = -1.f;
	turn[ 3 ][ 0 ] = static_cast<float>( SIZE );
	turn[ 3 ][ 1 ] = static_cast<float>( SIZE );
	check( turn, 38, 90 );

	glDeleteTextures( 1, &normal );
}
} // namespace
