#include "editor/systems/LightOverlaySystem.h"
#include "editor/systems/LightOverlayShapes.h"
#include "Core/ECS/Registry.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/ECS/Components/LightComponent.h"
#include "Core/ECS/Components/TransformComponent.h"
#include "Core/Resources/AssetManager.h"
#include "Core/Systems/LightCollector.h"

#include <Rendering/Core/Camera2D.h>
#include <Rendering/Core/Renderer.h>
#include <Rendering/Core/ShapeBatchRenderer.h>
#include <Rendering/Essentials/Shader.h>

using namespace Scion::Core::ECS;
using namespace Scion::Rendering;

namespace Scion::Editor
{
LightOverlaySystem::LightOverlaySystem()
	: m_pShapeRenderer{ std::make_unique<ShapeRenderer>() }
{
}

LightOverlaySystem::~LightOverlaySystem() = default;

void LightOverlaySystem::Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera,
								 entt::entity selected )
{
	auto& enttRegistry = registry.GetRegistry();
	if ( selected == entt::null || !enttRegistry.valid( selected ) )
		return;

	const auto* pLight = enttRegistry.try_get<LightComponent>( selected );
	const auto* pTransform = enttRegistry.try_get<TransformComponent>( selected );
	if ( !pLight || !pTransform )
		return;

	Scion::Core::Systems::LightCollector::LightShape shape{};
	if ( !Scion::Core::Systems::LightCollector::ComputeShape(
			 *pLight, pTransform->position, pTransform->scale, pTransform->rotation, shape ) )
	{
		return;
	}

	auto& assetManager = MAIN_REGISTRY().GetAssetManager();
	auto colorShader = assetManager.GetShader( "color" );
	if ( !colorShader || colorShader->ShaderProgramID() == 0 )
		return;

	colorShader->Enable();
	MAIN_REGISTRY().GetRenderer().SetCamera( camera );

	m_pShapeRenderer->Begin();
	BuildLightOverlay( *m_pShapeRenderer, shape, pLight->bEnabled, camera.GetScale() );

	// The shader must stay enabled until Render, End can flush full windows
	m_pShapeRenderer->End();
	m_pShapeRenderer->Render();
	colorShader->Disable();
}

} // namespace Scion::Editor
