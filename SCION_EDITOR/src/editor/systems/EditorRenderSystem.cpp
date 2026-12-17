#include "editor/systems/EditorRenderSystem.h"
#include "Core/Resources/AssetManager.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include <Rendering/Core/Camera2D.h>
#include <Rendering/Essentials/Shader.h>
#include <Rendering/Essentials/Texture.h>
#include <Rendering/Core/BatchRenderer.h>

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
{
}

EditorRenderSystem::~EditorRenderSystem() = default;

void EditorRenderSystem::Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera,
								 const std::unordered_set<int>& hiddenLayers )
{
	auto& mainRegistry = MAIN_REGISTRY();
	auto& assetManager = mainRegistry.GetAssetManager();

	auto spriteShader = assetManager.GetShader( "basic" );
	auto cam_mat = camera.GetCameraMatrix();

	if ( spriteShader->ShaderProgramID() == 0 )
	{
		SCION_ERROR( "Sprite shader program has not been set correctly!" );
		return;
	}

	// enable the shader
	spriteShader->Enable();
	spriteShader->SetUniformMat4( "uProjection", cam_mat );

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
			return;
		}

		glm::vec4 spriteRect{ transform.position.x, transform.position.y, sprite.width, sprite.height };
		glm::vec4 uvRect{ sprite.uvs.u, sprite.uvs.v, sprite.uvs.uvWidth, sprite.uvs.uvHeight };

		glm::mat4 model = Scion::Core::RSTModel( transform, sprite.width, sprite.height );

		if ( sprite.bIsoMetric )
		{
			m_pBatchRenderer->AddSpriteIso( spriteRect,
											uvRect,
											pTexture->GetID(),
											sprite.isoCellX,
											sprite.isoCellY,
											sprite.layer,
											model,
											sprite.color );
		}
		else
		{
			m_pBatchRenderer->AddSprite( spriteRect, uvRect, pTexture->GetID(), sprite.layer, model, sprite.color );
		}
	}

	m_pBatchRenderer->End();
	m_pBatchRenderer->Render();

	spriteShader->Disable();
}

} // namespace Scion::Editor
