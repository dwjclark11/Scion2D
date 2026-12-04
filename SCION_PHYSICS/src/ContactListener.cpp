#include "Physics/ContactListener.h"
#include "Physics/World.h"
#include <Logger/Logger.h>

#include <algorithm>
#include <entt/entt.hpp>

namespace Scion::Physics
{
namespace
{
UserData* GetObjectUserData( jade::b2d::ShapeId shapeId )
{
	const jade::b2d::ShapeRef shape{ shapeId };
	if ( !shape.IsValid() )
		return nullptr;

	auto* pUserData = shape.GetUserData<UserData>();
	if ( !pUserData || pUserData->typeId != entt::type_hash<ObjectData>::value() )
		return nullptr;

	return pUserData;
}

ObjectData* GetObjectData( UserData* pUserData )
{
	return pUserData ? std::any_cast<ObjectData>( &pUserData->userData ) : nullptr;
}

// onPreSolve may return:
//   - nothing / nil            -> contact proceeds unmodified
//   - true / false             -> allow / disable the contact (original contract, unchanged)
//   - a table                  -> { allowed = bool (default true) }
//     friction and restitution fields are no longer applied, Box2D 3 mixes them per world, not per contact.
// Returns false if the contact was disabled (caller should stop, the other side's result no longer matters).
bool ApplyPreSolveResult( jade::b2d::Manifold& manifold, const sol::protected_function_result& result )
{
	if ( !result.valid() )
	{
		sol::error err = result;
		SCION_ERROR( "Lua error in PreSolve: {}", err.what() );
		return true;
	}

	sol::object retVal = result.get<sol::object>();

	if ( retVal.get_type() == sol::type::boolean )
	{
		if ( !retVal.as<bool>() )
		{
			manifold.pointCount = 0;
			return false;
		}
		return true;
	}

	if ( retVal.get_type() == sol::type::table )
	{
		sol::table t = retVal.as<sol::table>();

		if ( !t.get_or( "allowed", true ) )
		{
			manifold.pointCount = 0;
			return false;
		}

		static bool bWarned{ false };
		sol::optional<float> optFriction = t[ "friction" ];
		sol::optional<float> optRestitution = t[ "restitution" ];
		if ( !bWarned && ( optFriction || optRestitution ) )
		{
			bWarned = true;
			SCION_WARN(
				"onPreSolve friction and restitution overrides are ignored. Box2D 3 has no per contact override." );
		}
	}

	return true;
}
} // namespace

ContactListener::~ContactListener()
{
	// The world must not keep a pointer to a listener that is gone
	if ( m_pWorld )
		m_pWorld->SetContactListener( nullptr );
}

void ContactListener::SetUserContacts( UserData* a, UserData* b )
{
	m_pUserDataA = a;
	m_pUserDataB = b;
}

void ContactListener::ProcessEvents( jade::b2d::WorldRef world )
{
	const auto contactEvents = world.GetContactEvents();
	const auto sensorEvents = world.GetSensorEvents();

	for ( const auto& event : contactEvents.end )
		EndContact( event.shapeIdA, event.shapeIdB );

	for ( const auto& event : sensorEvents.end )
		EndContact( event.sensorShapeId, event.visitorShapeId );

	for ( const auto& event : contactEvents.begin )
		BeginContact( event.shapeIdA, event.shapeIdB );

	for ( const auto& event : sensorEvents.begin )
		BeginContact( event.sensorShapeId, event.visitorShapeId );

	RunHitEvents( world );
	RunPostSolve();
}

void ContactListener::BeginContact( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB )
{
	UserData* a_data = GetObjectUserData( shapeIdA );
	UserData* b_data = GetObjectUserData( shapeIdB );

	ObjectData* a_any = GetObjectData( a_data );
	ObjectData* b_any = GetObjectData( b_data );

	if ( !a_any || !b_any )
	{
		SetUserContacts( nullptr, nullptr );
		return;
	}

	a_any->AddContact( b_any );
	b_any->AddContact( a_any );

	SetUserContacts( a_data, b_data );

	m_ActivePairs.push_back( ActivePair{ .shapeIdA = shapeIdA,
										 .shapeIdB = shapeIdB,
										 .bodyIdA = jade::b2d::ShapeRef{ shapeIdA }.GetBodyId(),
										 .bodyIdB = jade::b2d::ShapeRef{ shapeIdB }.GetBodyId(),
										 .pUserDataA = a_data,
										 .pUserDataB = b_data } );
}

void ContactListener::EndContact( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB )
{
	// The shapes may already be destroyed, so the pair is looked up by id and not through the shapes
	auto pairItr = std::ranges::find_if( m_ActivePairs, [ & ]( const ActivePair& pair ) {
		return ( pair.shapeIdA == shapeIdA && pair.shapeIdB == shapeIdB ) ||
			   ( pair.shapeIdA == shapeIdB && pair.shapeIdB == shapeIdA );
	} );

	if ( pairItr == m_ActivePairs.end() )
	{
		SetUserContacts( nullptr, nullptr );
		return;
	}

	const ActivePair pair{ *pairItr };
	m_ActivePairs.erase( pairItr );
	ReleasePair( pair );
}

void ContactListener::ReleasePair( const ActivePair& pair )
{
	ObjectData* a_any = GetObjectData( pair.pUserDataA );
	ObjectData* b_any = GetObjectData( pair.pUserDataB );

	if ( a_any && b_any )
	{
		a_any->RemoveContact( b_any );
		b_any->RemoveContact( a_any );
	}

	SetUserContacts( nullptr, nullptr );
}

void ContactListener::DetachBody( jade::b2d::BodyRef body )
{
	const auto bodyId{ body.GetId() };

	std::vector<ActivePair> released{};
	std::erase_if( m_ActivePairs, [ & ]( const ActivePair& pair ) {
		if ( pair.bodyIdA != bodyId && pair.bodyIdB != bodyId )
			return false;

		released.push_back( pair );
		return true;
	} );

	for ( const auto& pair : released )
		ReleasePair( pair );

	std::erase_if( m_PostSolveShapes, [ & ]( jade::b2d::ShapeId shapeId ) {
		const jade::b2d::ShapeRef shape{ shapeId };
		return !shape.IsValid() || shape.GetBodyId() == bodyId;
	} );
}

void ContactListener::WatchPostSolve( jade::b2d::ShapeRef shape )
{
	if ( !shape.IsValid() )
		return;

	if ( std::ranges::find( m_PostSolveShapes, shape.GetId() ) == m_PostSolveShapes.end() )
		m_PostSolveShapes.push_back( shape.GetId() );
}

void ContactListener::RunHitEvents( jade::b2d::WorldRef world )
{
	const auto hits = world.GetContactEvents().hit;
	if ( hits.empty() )
		return;

	// The event memory is only valid until the world changes, and Lua may change it
	const std::vector<jade::b2d::ContactHitEvent> events{ hits.begin(), hits.end() };

	for ( const auto& event : events )
	{
		for ( int side = 0; side < 2; ++side )
		{
			const auto selfId{ side == 0 ? event.shapeIdA : event.shapeIdB };
			const auto otherId{ side == 0 ? event.shapeIdB : event.shapeIdA };

			ObjectData* self = GetObjectData( GetObjectUserData( selfId ) );
			ObjectData* other = GetObjectData( GetObjectUserData( otherId ) );

			if ( !self || !other || !self->onHit.valid() )
				continue;

			// The normal points from A to B, hand each side the normal that points at the other one
			const auto normal{ side == 0 ? event.normal : -event.normal };

			// Plain tables so this module does not need the math library, point is in world meters
			sol::state_view lua{ self->onHit.lua_state() };
			auto point = lua.create_table_with( "x", event.point.x, "y", event.point.y );
			auto direction = lua.create_table_with( "x", normal.x, "y", normal.y );

			// The callback may destroy its own owner, so call a copy of the function
			const sol::protected_function onHit{ self->onHit };
			auto result = onHit( *other, event.approachSpeed, point, direction );
			if ( !result.valid() )
			{
				sol::error err = result;
				SCION_ERROR( "Lua error in OnHit: {}", err.what() );
			}
		}
	}
}

void ContactListener::RunPostSolve()
{
	if ( m_PostSolveShapes.empty() )
		return;

	// Lua may create or destroy bodies, so work on a copy and look everything up again for each call
	const auto watched{ m_PostSolveShapes };

	for ( const auto shapeId : watched )
	{
		const jade::b2d::ShapeRef shape{ shapeId };
		if ( !shape.IsValid() )
			continue;

		// A static shape is never awake itself, so a contact counts when either body is awake
		const bool bSelfAwake{ jade::b2d::BodyRef{ shape.GetBodyId() }.IsAwake() };

		for ( const auto& contact : shape.GetContacts() )
		{
			const auto otherId{ contact.shapeIdA == shapeId ? contact.shapeIdB : contact.shapeIdA };
			if ( !bSelfAwake && !jade::b2d::BodyRef{ jade::b2d::ShapeRef{ otherId }.GetBodyId() }.IsAwake() )
				continue;

			ObjectData* a_any = GetObjectData( GetObjectUserData( shapeId ) );
			ObjectData* b_any = GetObjectData( GetObjectUserData( otherId ) );

			if ( !a_any || !b_any || !a_any->onPostSolve.valid() )
				continue;

			ContactImpulseInfo contactInfo{};
			const auto& manifold{ contact.manifold };

			for ( int i = 0; i < manifold.pointCount; ++i )
			{
				// The total is the impulse over every sub-step of the step, like the 2.4 impulse
				contactInfo.normalImpulses.push_back( manifold.points[ i ].totalNormalImpulse );
				contactInfo.tangentImpulses.push_back( manifold.points[ i ].tangentImpulse );
			}

			contactInfo.count = manifold.pointCount;

			// Dereference to pass by reference to Lua!
			// The callback may destroy its own owner, so call a copy of the function
			const sol::protected_function onPostSolve{ a_any->onPostSolve };
			auto result = onPostSolve( *b_any, contactInfo );
			if ( !result.valid() )
			{
				sol::error err = result;
				SCION_ERROR( "Lua error in PostSolve: {}", err.what() );
			}
		}
	}
}

void ContactListener::PreSolve( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB,
								jade::b2d::Manifold& manifold )
{
	ObjectData* a_any = GetObjectData( GetObjectUserData( shapeIdA ) );
	ObjectData* b_any = GetObjectData( GetObjectUserData( shapeIdB ) );

	if ( !a_any || !b_any )
		return;

	try
	{
		if ( a_any->onPreSolve.valid() )
		{
			if ( !ApplyPreSolveResult( manifold, a_any->onPreSolve( sol::lua_nil, b_any ) ) )
				return;
		}

		if ( b_any->onPreSolve.valid() )
		{
			if ( !ApplyPreSolveResult( manifold, b_any->onPreSolve( sol::lua_nil, a_any ) ) )
				return;
		}
	}
	catch ( const std::exception& ex )
	{
		// This runs inside Box2D's step and must not throw
		SCION_ERROR( "Exception in PreSolve: {}", ex.what() );
	}
}

} // namespace Scion::Physics
