#include "Core/Systems/RenderSystem.h"
#include "Core/Systems/LightingPipeline.h"
#include "Core/Systems/SpriteNormals.h"
#include "Core/Scene/SceneManager.h"
#include "Core/Resources/AssetManager.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include <Rendering/Core/Camera2D.h>
#include <Rendering/Core/Renderer.h>
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/Texture.h>
#include <Rendering/Core/BatchRenderer.h>

#include "ScionUtilities/HelperUtilities.h"

#include <Logger/Logger.h>

#include "Core/Profiling/ProfileCollector.h"

#include <ranges>

using namespace Scion::Core::ECS;
using namespace Scion::Rendering;
using namespace Scion::Resources;

namespace Scion::Core::Systems
{
RenderSystem::RenderSystem()
	: m_pBatchRenderer{ std::make_unique<SpriteBatchRenderer>() }
	, m_pLightingPipeline{ std::make_unique<LightingPipeline>() }
{
}

RenderSystem::~RenderSystem() = default;

const LightingStats& RenderSystem::GetLightingStats() const
{
	return m_pLightingPipeline->GetStats();
}

void RenderSystem::SetGpuTimingEnabled( bool bEnabled )
{
	m_pLightingPipeline->SetGpuTimingEnabled( bEnabled );
}

bool RenderSystem::GetGpuMs( float& outMs ) const
{
	const auto* pTimer = m_pLightingPipeline->GetGpuTimer();
	if ( !pTimer || !pTimer->HasResult() )
		return false;

	outMs = pTimer->AverageMs();
	return true;
}

void RenderSystem::Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera )
{
	SCION_SYSTEM_ZONE( "RenderSystem" );

	auto& mainRegistry = MAIN_REGISTRY();
	auto& assetManager = mainRegistry.GetAssetManager();

	auto pBasicShader = assetManager.GetShader( "basic" );

	if ( !pBasicShader || pBasicShader->ShaderProgramID() == 0 )
	{
		SCION_ERROR( "Sprite shader program has not been set correctly!" );
		return;
	}

	// Declared before the scene pass so the composite is part of the measured GPU time
	auto gpuScope = m_pLightingPipeline->MeasureGpu();

	// Everything below draws into the scene target when lighting is on, the composite runs at the end of Update
	SceneLighting lighting;
	lighting.pRegistry = &registry;
	lighting.pCamera = &camera;
	lighting.bEnabled = LightingPipeline::IsProjectLightingEnabled();
	lighting.bNormalMaps = lighting.bEnabled && CanDrawNormals( assetManager );

	if ( auto* pSceneData = registry.TryGetContext<std::unique_ptr<Scion::Core::SceneManagerData>>() )
	{
		lighting.ambient = ( *pSceneData )->ambient;
		lighting.sSceneName = ( *pSceneData )->sSceneName;
	}

	auto scenePass = m_pLightingPipeline->BeginScenePass( lighting );

	// The scene target has a normal attachment only when the shader that writes it is the one in use
	const bool bNormals = scenePass.UsesNormals();
	auto spriteShader = bNormals ? assetManager.GetShader( SPRITE_NORMALS_SHADER_NAME ) : pBasicShader;
	SpriteNormalLookup normalLookup{ assetManager, bNormals };

	// enable the shader
	spriteShader->Enable();
	mainRegistry.GetRenderer().SetCamera( camera );

	m_pBatchRenderer->Begin();

	auto spriteView = registry.GetRegistry().view<SpriteComponent, TransformComponent>( entt::exclude<UIComponent> );

	for ( const auto entity : spriteView )
	{
		const auto& transform = spriteView.get<TransformComponent>( entity );
		const auto& sprite = spriteView.get<SpriteComponent>( entity );

		if ( !Scion::Core::EntityInView( transform, sprite.width, sprite.height, camera ) )
			continue;

		if ( sprite.sTextureName.empty() || sprite.bHidden )
			continue;

		const auto& pTexture = assetManager.GetTexture( sprite.sTextureName );
		if ( !pTexture )
		{
			SCION_ERROR( "Texture [{0}] was not created correctly!", sprite.sTextureName );
			continue;
		}

		glm::vec4 spriteRect{ transform.position.x + sprite.renderOffset.x,
							  transform.position.y + sprite.renderOffset.y,
							  sprite.width,
							  sprite.height };

		glm::vec4 uvRect{ sprite.uvs.u, sprite.uvs.v, sprite.uvs.uvWidth, sprite.uvs.uvHeight };

		glm::mat4 model = Scion::Core::RSTModel( transform, sprite.width, sprite.height );
		const GLuint normalID = normalLookup.Get( sprite.sTextureName );

		if ( sprite.bIsoMetric )
		{
			m_pBatchRenderer->AddSpriteIso( spriteRect,
											uvRect,
											pTexture->GetID(),
											sprite.isoCellX,
											sprite.isoCellY,
											sprite.layer,
											model,
											sprite.color,
											normalID );
		}
		else
		{
			m_pBatchRenderer->AddSprite(
				spriteRect, uvRect, pTexture->GetID(), sprite.layer, model, sprite.color, normalID );
		}
	}

	m_pBatchRenderer->End();
	m_pBatchRenderer->Render();

	spriteShader->Disable();
}

void RenderSystem::CreateRenderSystemLuaBind( sol::state& lua, Scion::Core::ECS::Registry& registry )
{
	auto& pCamera = registry.GetContext<std::unique_ptr<Camera2D>>();

	SCION_ASSERT( pCamera && "A camera must exist in the current scene!" );

	lua.new_usertype<RenderSystem>( "RenderSystem",
									sol::call_constructor,
									sol::constructors<RenderSystem()>(),
									"update",
									[ & ]( RenderSystem& system, Registry& reg ) { system.Update( reg, *pCamera ); } );
}

} // namespace Scion::Core::Systems
