#include "Physics/World.h"
#include "Physics/ContactListener.h"
#include <Logger/Logger.h>

namespace Scion::Physics
{
World::World( jade::b2d::Vec2 gravity )
{
	auto worldDef{ jade::b2d::WorldDef::Default() };
	worldDef.gravity = gravity;
	// Lua callbacks run inside Step, so the solver must stay on the calling thread
	worldDef.workerCount = 1;

	auto result{ jade::b2d::World::Create( worldDef ) };
	if ( !result )
	{
		SCION_ERROR( "Failed to create the physics world: {}", jade::b2d::ToString( result.error() ) );
		return;
	}

	m_World = std::move( *result );
	m_World.SetUserData( this );
}

World::~World()
{
	if ( m_pContactListener )
		m_pContactListener->m_pWorld = nullptr;

	m_pContactListener = nullptr;
}

bool World::IsValid() const noexcept
{
	return m_World.IsValid();
}

jade::b2d::WorldRef World::GetRef() const noexcept
{
	return jade::b2d::WorldRef{ m_World.GetId() };
}

void World::Step( float timeStep )
{
	if ( !IsValid() )
		return;

	m_bStepping = true;
	m_World.Step( timeStep, m_SubStepCount );
	m_bStepping = false;

	if ( m_pContactListener )
		m_pContactListener->ProcessEvents( GetRef() );

	m_Deferred.clear();
}

void World::SetContactListener( ContactListener* pListener )
{
	if ( m_pContactListener && m_pContactListener != pListener )
		m_pContactListener->m_pWorld = nullptr;

	m_pContactListener = pListener;

	if ( pListener )
		pListener->m_pWorld = this;

	if ( !IsValid() )
		return;

	if ( !pListener )
	{
		m_World.SetPreSolveCallback( jade::b2d::PreSolveCallback{} );
		return;
	}

	m_World.SetPreSolveCallback(
		[ pListener ]( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB, jade::b2d::Manifold& manifold ) {
			pListener->PreSolve( shapeIdA, shapeIdB, manifold );
		} );
}

void World::DetachBody( jade::b2d::BodyRef body )
{
	if ( m_pContactListener )
		m_pContactListener->DetachBody( body );
}

void World::DeferDestroy( std::unique_ptr<jade::b2d::Body> pBody )
{
	m_Deferred.push_back( std::move( pBody ) );
}

World* GetWorldFromBody( jade::b2d::BodyRef body )
{
	if ( !body.IsValid() )
		return nullptr;

	const jade::b2d::WorldRef world{ body.GetWorldId() };
	if ( !world.IsValid() )
		return nullptr;

	return world.GetUserData<World>();
}

} // namespace Scion::Physics
