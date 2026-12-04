#include "Core/Systems/PhysicsSystem.h"
#include "Core/ECS/Registry.h"
#include "Core/ECS/Components/BoxColliderComponent.h"
#include "Core/ECS/Components/CircleColliderComponent.h"
#include "Core/ECS/Components/TransformComponent.h"
#include "Core/ECS/Components/PhysicsComponent.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include <Logger/Logger.h>

using namespace Scion::Core::ECS;

namespace Scion::Core::Systems
{

PhysicsSystem::PhysicsSystem()
{
}

void PhysicsSystem::Update( Scion::Core::ECS::Registry& registry )
{
	auto boxView = registry.GetRegistry().view<PhysicsComponent, TransformComponent, BoxColliderComponent>();
	auto& coreEngine = CoreEngineData::GetInstance();

	float hScaledWidth = coreEngine.ScaledWidth() * 0.5f;
	float hScaledHeight = coreEngine.ScaledHeight() * 0.5f;

	const float M2P = coreEngine.MetersToPixels();

	for ( auto entity : boxView )
	{
		auto& physics = boxView.get<PhysicsComponent>( entity );
		const auto rigidBody = physics.GetBody();

		if ( !rigidBody.IsValid() )
			continue;

		// If the entity is static, we can skip it
		if ( rigidBody.GetType() == jade::b2d::BodyType::Static )
			continue;

		auto& transform = boxView.get<TransformComponent>( entity );
		auto& boxCollider = boxView.get<BoxColliderComponent>( entity );

		const auto bodyPosition = rigidBody.GetPosition();

		transform.position.x = ( hScaledWidth + bodyPosition.x ) * M2P -
							   ( boxCollider.width * transform.scale.x ) * 0.5f - boxCollider.offset.x;

		transform.position.y = ( hScaledHeight + bodyPosition.y ) * M2P -
							   ( boxCollider.height * transform.scale.y ) * 0.5f - boxCollider.offset.y;

		if ( !rigidBody.GetMotionLocks().angularZ )
			transform.rotation = glm::degrees( rigidBody.GetRotation().GetAngle() );
	}

	auto circleView = registry.GetRegistry().view<PhysicsComponent, TransformComponent, CircleColliderComponent>();
	for ( auto entity : circleView )
	{
		auto& physics = circleView.get<PhysicsComponent>( entity );
		const auto rigidBody = physics.GetBody();

		if ( !rigidBody.IsValid() )
			continue;

		// If the entity is static, we can skip it
		if ( rigidBody.GetType() == jade::b2d::BodyType::Static )
			continue;

		auto& transform = circleView.get<TransformComponent>( entity );
		auto& circleCollider = circleView.get<CircleColliderComponent>( entity );

		const auto bodyPosition = rigidBody.GetPosition();

		transform.position.x = ( hScaledWidth + bodyPosition.x ) * M2P - ( circleCollider.radius * transform.scale.x ) -
							   circleCollider.offset.x;

		transform.position.y = ( hScaledHeight + bodyPosition.y ) * M2P -
							   ( circleCollider.radius * transform.scale.y ) - circleCollider.offset.y;

		if ( !rigidBody.GetMotionLocks().angularZ )
			transform.rotation = glm::degrees( rigidBody.GetRotation().GetAngle() );
	}
}
} // namespace Scion::Core::Systems
