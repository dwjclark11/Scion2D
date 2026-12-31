#include "editor/systems/EditorRenderSystem.h"
#include "Core/Systems/LightingPipeline.h"
#include "Core/Systems/SpriteNormals.h"
#include "Core/Resources/AssetManager.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include <Rendering/Core/Camera2D.h>
#include <Rendering/Core/Renderer.h>
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/Texture.h>
#include <Rendering/Core/BatchRenderer.h>

#include "Core/Profiling/ProfileCollector.h"

#include <Logger/Logger.h>

#include <ranges>

using namespace Scion::Core;
using namespace Scion::Core::ECS;
using namespace Scion::Rendering;
using namespace Scion::Resources;

namespace Scion::Editor
{
EditorRenderSystem::EditorRenderSystem()
	: m_pBatchRenderer{ std::make_unique<SpriteBatchRenderer>() }
	, m_pLightingPipeline{ std::make_unique<Scion::Core::Systems::LightingPipeline>() }
{
}

EditorRenderSystem::~EditorRenderSystem() = default;

void EditorRenderSystem::SetPreviewScene( std::string_view sSceneName, const glm::vec3& ambient )
{
	m_sPreviewSceneName.assign( sSceneName );
	m_PreviewAmbient = ambient;
}

void EditorRenderSystem::SetShowNormals( bool bShow )
{
	m_pLightingPipeline->SetShowNormals( bShow );
}

bool EditorRenderSystem::IsShowingNormals() const
{
	return m_pLightingPipeline->IsShowingNormals();
}

const Scion::Core::Systems::LightingStats& EditorRenderSystem::GetLightingStats() const
{
	return m_pLightingPipeline->GetStats();
}

void EditorRenderSystem::SetGpuTimingEnabled( bool bEnabled )
{
	m_pLightingPipeline->SetGpuTimingEnabled( bEnabled );
}

bool EditorRenderSystem::GetGpuMs( float& outMs ) const
{
	const auto* pTimer = m_pLightingPipeline->GetGpuTimer();
	if ( !pTimer || !pTimer->HasResult() )
		return false;

	outMs = pTimer->AverageMs();
	return true;
}

void EditorRenderSystem::Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera,
								 const std::unordered_set<int>& hiddenLayers )
{
	SCION_SYSTEM_ZONE( "EditorRenderSystem" );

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
	Scion::Core::Systems::SceneLighting lighting;
	lighting.pRegistry = &registry;
	lighting.pCamera = &camera;
	lighting.ambient = m_PreviewAmbient;
	lighting.sSceneName = m_sPreviewSceneName;
	lighting.bEnabled = m_bPreviewLighting && Scion::Core::Systems::LightingPipeline::IsProjectLightingEnabled();
	lighting.bNormalMaps = lighting.bEnabled && Scion::Core::Systems::CanDrawNormals( assetManager );

	auto scenePass = m_pLightingPipeline->BeginScenePass( lighting );

	// The scene target has a normal attachment only when the shader that writes it is the one in use
	const bool bNormals = scenePass.UsesNormals();
	auto spriteShader =
		bNormals ? assetManager.GetShader( Scion::Core::Systems::SPRITE_NORMALS_SHADER_NAME ) : pBasicShader;
	Scion::Core::Systems::SpriteNormalLookup normalLookup{ assetManager, bNormals };

	// enable the shader
	spriteShader->Enable();
	mainRegistry.GetRenderer().SetCamera( camera );

	m_pBatchRenderer->Begin();

	auto spriteView = registry.GetRegistry().view<SpriteComponent, TransformComponent>( entt::exclude<UIComponent> );
	std::function<bool( entt::entity )> filterFunc;

	// Hidden layers only filter out tiles. Anything else on the same layer value is still drawn.
	if ( hiddenLayers.empty() )
	{
		filterFunc = []( entt::entity ) { return true; };
	}
	else
	{
		filterFunc = [ & ]( entt::entity entity ) {
			if ( !registry.GetRegistry().all_of<TileComponent>( entity ) )
				return true;

			return !hiddenLayers.contains( spriteView.get<SpriteComponent>( entity ).layer );
		};
	}

	for ( const auto& entity : std::views::filter( spriteView, filterFunc ) )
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

		glm::vec4 spriteRect{ transform.position.x, transform.position.y, sprite.width, sprite.height };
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

} // namespace Scion::Editor
