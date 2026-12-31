#include "Core/Systems/LightingPipeline.h"
#include "Core/Systems/LightingSystem.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/CoreUtilities/EngineShaders.h"

#include <Rendering/Buffers/SceneRenderTarget.h>
#include <Rendering/Core/FullscreenTriangle.h>
#include <Rendering/Core/LightBatchRenderer.h>
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/ShaderLoader.h>
#include <Logger/Logger.h>
#include "Core/Profiling/ProfileCollector.h"

#include <functional>

using namespace Scion::Rendering;

namespace Scion::Core::Systems
{
LightingPipeline::ScenePass::~ScenePass()
{
	if ( m_pPipeline )
		m_pPipeline->Finish();
}

LightingPipeline::LightingPipeline() = default;
LightingPipeline::~LightingPipeline() = default;

bool LightingPipeline::IsProjectLightingEnabled()
{
	return CORE_GLOBALS().IsLightingEnabled();
}

bool LightingPipeline::IsProjectNormalMapsEnabled()
{
	return CORE_GLOBALS().IsLightingEnabled() && CORE_GLOBALS().AreNormalMapsEnabled();
}

void LightingPipeline::SetGpuTimingEnabled( bool bEnabled )
{
	if ( bEnabled == ( m_pGpuTimer != nullptr ) )
		return;

	m_pGpuTimer = bEnabled ? std::make_unique<Scion::Rendering::GpuTimer>() : nullptr;
}

bool LightingPipeline::Initialize()
{
	if ( m_pCompositeShader )
		return true;

	m_pCompositeShader = ShaderLoader::CreateFromMemory( Shaders::compositeShaderVert, Shaders::compositeShaderFrag );

	if ( !m_pCompositeShader || m_pCompositeShader->ShaderProgramID() == 0 )
	{
		SCION_ERROR( "Failed to create the lighting composite shader. Lighting is disabled." );
		m_pCompositeShader.reset();
		m_bInitFailed = true;
		return false;
	}

	m_pLightShader = ShaderLoader::CreateFromMemory( Shaders::lightShaderVert, Shaders::lightShaderFrag );

	if ( !m_pLightShader || m_pLightShader->ShaderProgramID() == 0 )
	{
		SCION_ERROR( "Failed to create the light shader. Lighting is disabled." );
		m_pLightShader.reset();
		m_pCompositeShader.reset();
		m_bInitFailed = true;
		return false;
	}

	m_pTarget = std::make_unique<SceneRenderTarget>();
	m_pTriangle = std::make_unique<FullscreenTriangle>();
	m_pLightRenderer = std::make_unique<LightBatchRenderer>();
	m_pLightingSystem = std::make_unique<LightingSystem>();
	return true;
}

LightingPipeline::ScenePass LightingPipeline::BeginScenePass( const SceneLighting& lighting )
{
	// An inactive frame reports no lights and no targets, only the frame count carries over
	m_Stats = LightingStats{ .frames = m_Stats.frames + 1 };
	m_bNormalsActive = false;

	// Turning lighting off also clears a remembered target failure, so turning it on tries again
	if ( !lighting.bEnabled )
		m_TargetRetry.Reset();

	if ( !lighting.bEnabled || m_bInitFailed || !lighting.pRegistry || !lighting.pCamera )
		return ScenePass{};

	m_SavedState.Capture();

	const int width = m_SavedState.Width();
	const int height = m_SavedState.Height();

	const TargetConfig config{ width, height, lighting.bNormalMaps };
	if ( width <= 0 || height <= 0 || m_TargetRetry.ShouldSkip( config ) )
		return ScenePass{};

	if ( !Initialize() || !m_pTarget->Resize( width, height, lighting.bNormalMaps ) )
	{
		m_TargetRetry.Failed( config );
		// Initialize and Resize change no bindings (DSA), so there is nothing to restore
		return ScenePass{};
	}

	m_TargetRetry.Reset();
	m_bNormalsActive = m_pTarget->HasNormals();

	m_pRegistry = lighting.pRegistry;
	m_pCamera = lighting.pCamera;
	m_Ambient = lighting.ambient;

	// A different registry or scene name counts as a new scene for the Max Lights warning
	m_SceneKey =
		std::hash<std::string_view>{}( lighting.sSceneName ) ^ ( std::hash<const void*>{}( lighting.pRegistry ) << 1 );
	m_sSceneName = lighting.sSceneName;

	// Before the clear, which obeys the scissor test and the color mask
	GLStateScope::SetOffscreenState();

	m_pTarget->BindScene();
	m_pTarget->ClearScene();

	// Premultiplied result: color is accumulated with the source alpha, alpha with a source alpha of one.
	// Blending is always on here, the composite needs the stored alpha to blend over the destination.
	glEnable( GL_BLEND );
	glBlendFuncSeparate( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA );

	return ScenePass{ this };
}

void LightingPipeline::Finish()
{
	RenderLights();
	Composite();
	m_SavedState.Restore();

	m_pRegistry = nullptr;
	m_pCamera = nullptr;
	m_sSceneName = {};
}

void LightingPipeline::RenderLights()
{
	SCION_SUBSYSTEM_ZONE( "Lights" );

	// Again, the draws inside the scene pass may have changed it
	GLStateScope::SetOffscreenState();

	m_pTarget->BindLight();
	m_pTarget->ClearLight( m_Ambient );

	// Read every frame, so changing Max Lights needs no restart and no shader change
	const auto maxLights = static_cast<std::size_t>( ClampMaxLights( CORE_GLOBALS().GetMaxLights() ) );

	m_pLightRenderer->SetCapacity( maxLights );
	const std::size_t found = m_pLightingSystem->Collect( *m_pRegistry, *m_pCamera, maxLights, m_Lights );

	if ( m_CapWarning.ShouldWarn( m_SceneKey, found, maxLights ) )
	{
		const std::string_view sScene = m_sSceneName.empty() ? std::string_view{ "unnamed" } : m_sSceneName;
		SCION_WARN( "Scene [{}] has {} lights in view and Max Lights is {}. Only the {} closest to the camera are "
					"drawn. Raise Max Lights in Project Settings > Graphics to draw them all.",
					sScene,
					found,
					maxLights,
					maxLights );
	}

	// The shader reads the scene normals only when they exist. The light buffer is the draw target here, so the
	// scene normal texture can be sampled.
	m_pLightShader->SetUniformInt( "uNormalMaps", m_bNormalsActive ? 1 : 0 );
	m_pTarget->BindNormals( 0 );

	const std::size_t drawn = m_pLightRenderer->Render( *m_pLightShader, m_Lights );

	m_Stats.bActive = true;
	m_Stats.lightsFound = found;
	m_Stats.lightsDrawn = drawn;
	m_Stats.maxLights = maxLights;
	m_Stats.width = m_pTarget->Width();
	m_Stats.height = m_pTarget->Height();
	m_Stats.targetBytes = m_pTarget->GetTextureBytes();
	m_Stats.bNormalMaps = m_bNormalsActive;
	m_Stats.instanceBufferBytes = m_pLightRenderer->GetBufferBytes();
}

void LightingPipeline::Composite()
{
	SCION_SUBSYSTEM_ZONE( "LightComposite" );

	m_SavedState.RestoreTarget();

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_STENCIL_TEST );
	glDisable( GL_CULL_FACE );
	glBlendEquation( GL_FUNC_ADD );
	glEnable( GL_BLEND );
	glBlendFuncSeparate( GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA );

	m_pTarget->BindTextures( 0, 1 );
	m_pTarget->BindNormals( 2 );

	m_pCompositeShader->SetUniformInt( "uShowNormals", m_bShowNormals && m_bNormalsActive ? 1 : 0 );
	m_pCompositeShader->Enable();
	m_pCompositeShader->SetUniformVec2(
		"uOrigin", static_cast<float>( m_SavedState.X() ), static_cast<float>( m_SavedState.Y() ) );
	m_pTriangle->Draw();
	m_pCompositeShader->Disable();
}

} // namespace Scion::Core::Systems
