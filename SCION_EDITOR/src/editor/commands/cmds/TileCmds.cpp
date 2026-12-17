#include "editor/commands/cmds/TileCmds.h"
#include "editor/scene/SceneObject.h"
#include "Core/ECS/Registry.h"
#include "Core/ECS/Entity.h"
#include "Core/ECS/Components/AllComponents.h"

#include "Logger/Logger.h"
#include "editor/utilities/EditorUtilities.h"

using namespace Scion::Core;
using namespace Scion::Core::ECS;

namespace Scion::Editor
{

void ClearTileLayerCmd::undo()
{
	SCION_ASSERT( pSceneObject && "The SceneObject cannot be nullptr." );

	if ( !pSceneObject )
	{
		SCION_ERROR( "Failed to undo clear tile layer. SceneObject was not set correctly." );
		return;
	}

	auto* pRegistry = pSceneObject->GetRegistryPtr();
	if ( !pRegistry )
	{
		SCION_ERROR( "Failed to undo clear tile layer. Scene Registry was invalid." );
		return;
	}

	// Add the tiles back into the registry
	for ( const auto& tile : tilesRemoved )
	{
		Entity ent{ pRegistry, "", "" };
		ent.AddComponent<TransformComponent>( tile.transform );
		ent.AddComponent<SpriteComponent>( tile.sprite );
		ent.AddComponent<TileComponent>( static_cast<std::uint32_t>( ent.GetHandle() ) );

		if ( tile.bCollider )
		{
			ent.AddComponent<BoxColliderComponent>( tile.boxCollider );
		}

		if ( tile.bPhysics )
		{
			ent.AddComponent<PhysicsComponent>( tile.physics );
		}

		if ( tile.bAnimation )
		{
			ent.AddComponent<AnimationComponent>( tile.animation );
		}

		if ( tile.bCircle )
		{
			ent.AddComponent<CircleColliderComponent>( tile.circleCollider );
		}
	}
}

void ClearTileLayerCmd::redo()
{
	SCION_ASSERT( pSceneObject && "The SceneObject cannot be nullptr." );

	if ( !pSceneObject )
	{
		SCION_ERROR( "Failed to redo clear tile layer. SceneObject was not set correctly." );
		return;
	}

	auto* pRegistry = pSceneObject->GetRegistryPtr();
	if ( !pRegistry )
	{
		SCION_ERROR( "Failed to redo clear tile layer. Scene Registry was invalid." );
		return;
	}

	// Only tiles are removed. Game objects can share the layer value and must stay.
	auto view = pRegistry->GetRegistry().view<TileComponent, SpriteComponent>();
	for ( auto entity : view )
	{
		Entity ent{ pRegistry, entity };
		if ( ent.GetComponent<SpriteComponent>().layer == layer )
		{
			ent.Destroy();
		}
	}
}

} // namespace Scion::Editor
