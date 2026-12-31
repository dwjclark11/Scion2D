#include "Core/Systems/LightingSystem.h"
#include "Core/ECS/Components/LightComponent.h"
#include "Core/ECS/Components/TransformComponent.h"
#include "Core/ECS/Registry.h"
#include <Rendering/Core/Camera2D.h>

namespace Scion::Core::Systems
{
namespace
{
LightCollector::ViewCircle MakeViewCircle( const Scion::Rendering::Camera2D& camera )
{
	const float invScale = 1.f / camera.GetScale();
	const glm::vec2 size{ static_cast<float>( camera.GetWidth() ) * invScale,
						  static_cast<float>( camera.GetHeight() ) * invScale };

	// The camera position is the top left of the view, like in EntityInView
	const glm::vec2 topLeft = camera.GetPosition() - camera.GetScreenOffset();
	return LightCollector::ViewCircle{ topLeft + size * 0.5f, glm::length( size ) * 0.5f };
}
} // namespace

std::size_t LightingSystem::Collect( ECS::Registry& registry, const Scion::Rendering::Camera2D& camera,
									 std::size_t maxLights, std::vector<Scion::Rendering::LightInstance>& lights )
{
	m_Candidates.clear();
	lights.clear();

	const LightCollector::ViewCircle view = MakeViewCircle( camera );
	auto lightView = registry.GetRegistry().view<ECS::LightComponent, ECS::TransformComponent>();

	for ( const auto entity : lightView )
	{
		const auto& light = lightView.get<ECS::LightComponent>( entity );
		const auto& transform = lightView.get<ECS::TransformComponent>( entity );

		// The entity id, not the position in the view, so the pick does not change when storage is reordered
		LightCollector::TryAddCandidate( m_Candidates,
										 light,
										 transform.position,
										 transform.scale,
										 transform.rotation,
										 view,
										 static_cast<std::uint32_t>( entt::to_integral( entity ) ) );
	}

	const std::size_t found = m_Candidates.size();
	LightCollector::KeepClosest( m_Candidates, maxLights );

	lights.reserve( m_Candidates.size() );
	for ( const auto& candidate : m_Candidates )
		lights.push_back( candidate.instance );

	return found;
}

} // namespace Scion::Core::Systems
