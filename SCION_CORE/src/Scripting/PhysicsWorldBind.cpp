#include "Core/Scripting/PhysicsWorldBind.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/ECS/Components/PhysicsComponent.h"

#include <Physics/ContactListener.h>
#include <Physics/World.h>
#include <Logger/Logger.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

using namespace Scion::Physics;
using namespace Scion::Core::ECS;

namespace Scion::Core::Scripting
{
namespace
{
constexpr std::uint64_t ALL_BITS{ ~std::uint64_t{ 0 } };
constexpr float MIN_REST_LENGTH{ 0.01f };
// The pogo axis points up on screen, a half turn from the Box2D default
constexpr float PI_UP{ 3.14159265f };

// Pixels to world meters. The world origin is the middle of the window.
struct Units
{
	float pixelsToMeters{ 1.f };
	float halfWidth{ 0.f };
	float halfHeight{ 0.f };

	[[nodiscard]] jade::b2d::Vec2 ToWorld( const glm::vec2& pixels ) const
	{
		return { pixels.x * pixelsToMeters - halfWidth, pixels.y * pixelsToMeters - halfHeight };
	}

	[[nodiscard]] glm::vec2 ToPixels( const jade::b2d::Vec2& meters ) const
	{
		return { ( meters.x + halfWidth ) / pixelsToMeters, ( meters.y + halfHeight ) / pixelsToMeters };
	}

	[[nodiscard]] float Length( float pixels ) const { return pixels * pixelsToMeters; }
	[[nodiscard]] float ToPixelLength( float meters ) const { return meters / pixelsToMeters; }
};

Units GetUnits()
{
	auto& engineData = CoreEngineData::GetInstance();
	return Units{ engineData.PixelsToMeters(), engineData.ScaledWidth() * 0.5f, engineData.ScaledHeight() * 0.5f };
}

// The world is looked up for every call, it is replaced when the physics is set up again
class WorldAccess
{
  public:
	explicit WorldAccess( entt::registry& registry )
		: m_Registry{ registry }
	{
	}

	[[nodiscard]] Scion::Physics::World* Get() const
	{
		auto* pWorld = m_Registry.ctx().find<PhysicsWorld>();
		if ( !pWorld || !*pWorld || !( *pWorld )->IsValid() )
			return nullptr;

		return pWorld->get();
	}

	// Null while the solver runs or when there is no world
	[[nodiscard]] Scion::Physics::World* GetIdle() const
	{
		auto* pWorld = Get();
		if ( pWorld && pWorld->IsStepping() )
		{
			SCION_WARN( "Physics calls are not allowed while the world is stepping (pre-solve callbacks)." );
			return nullptr;
		}

		return pWorld;
	}

  private:
	entt::registry& m_Registry;
};

const ObjectData* GetObjectDataFromShape( jade::b2d::ShapeId shapeId )
{
	const jade::b2d::ShapeRef shape{ shapeId };
	if ( !shape.IsValid() )
		return nullptr;

	const auto* pUserData = shape.GetUserData<UserData>();
	if ( !pUserData || pUserData->typeId != entt::type_hash<ObjectData>::value() )
		return nullptr;

	return std::any_cast<ObjectData>( &pUserData->userData );
}

std::uint64_t MaskOrAll( const sol::optional<double>& mask )
{
	if ( !mask )
		return ALL_BITS;

	return static_cast<std::uint64_t>( *mask );
}

jade::b2d::QueryFilter MakeFilter( const sol::optional<double>& mask )
{
	return jade::b2d::QueryFilter{ .categoryBits = ALL_BITS, .maskBits = MaskOrAll( mask ) };
}

sol::object MakeNil( sol::this_state s )
{
	return sol::make_object( s, sol::lua_nil );
}

struct HitRecord
{
	jade::b2d::ShapeId shapeId{};
	jade::b2d::Vec2 point{};
	jade::b2d::Vec2 normal{};
	float fraction{ 0.f };
};

sol::table MakeHitTable( sol::this_state s, const Units& units, const HitRecord& hit )
{
	sol::state_view lua{ s };
	auto result = lua.create_table();

	if ( const auto* pObjectData = GetObjectDataFromShape( hit.shapeId ) )
	{
		result[ "data" ] = *pObjectData;
		result[ "entityID" ] = pObjectData->entityID;
		result[ "tag" ] = pObjectData->tag;
		result[ "group" ] = pObjectData->group;
	}

	result[ "point" ] = units.ToPixels( hit.point );
	result[ "normal" ] = glm::vec2{ hit.normal.x, hit.normal.y };
	result[ "fraction" ] = hit.fraction;
	return result;
}

sol::table MakeObjectDataTable( sol::this_state s, const std::vector<jade::b2d::ShapeId>& shapes )
{
	sol::state_view lua{ s };
	auto result = lua.create_table();
	int index{ 1 };

	for ( const auto shapeId : shapes )
	{
		if ( const auto* pObjectData = GetObjectDataFromShape( shapeId ) )
			result[ index++ ] = *pObjectData;
	}

	return result;
}

/* Extra PhysicsAttributes fields */
void BindPhysicsAttributes( sol::state& lua )
{
	sol::usertype<PhysicsAttributes> attributes = lua[ "PhysicsAttributes" ];

	attributes[ "bIsBullet" ] = &PhysicsAttributes::bIsBullet;
	attributes[ "bUseFilters" ] = &PhysicsAttributes::bUseFilters;
	attributes[ "filterCategory" ] = &PhysicsAttributes::filterCategory;
	attributes[ "filterMask" ] = &PhysicsAttributes::filterMask;
	attributes[ "groupIndex" ] = &PhysicsAttributes::groupIndex;
	attributes[ "bCapsule" ] = &PhysicsAttributes::bCapsule;
	attributes[ "capsuleHalfLength" ] = &PhysicsAttributes::capsuleHalfLength;
	attributes[ "cornerRadius" ] = &PhysicsAttributes::cornerRadius;
	attributes[ "bChain" ] = &PhysicsAttributes::bChain;
	attributes[ "bChainLoop" ] = &PhysicsAttributes::bChainLoop;
	attributes[ "linearDamping" ] = &PhysicsAttributes::linearDamping;
	attributes[ "angularDamping" ] = &PhysicsAttributes::angularDamping;
	attributes[ "angle" ] = &PhysicsAttributes::angle;

	// A Lua list of vec2 values, replaced as a whole
	attributes[ "points" ] = sol::property(
		[]( const PhysicsAttributes& attr, sol::this_state s ) {
			sol::state_view view{ s };
			auto result = view.create_table();
			int index{ 1 };
			for ( const auto& point : attr.points )
				result[ index++ ] = point;
			return result;
		},
		[]( PhysicsAttributes& attr, const sol::table& points ) {
			attr.points.clear();
			for ( std::size_t i = 1; i <= points.size(); ++i )
			{
				if ( sol::optional<glm::vec2> point = points[ i ] )
					attr.points.push_back( *point );
			}
		} );
}

/* Extra PhysicsComp methods. Positions are pixels, the rest is Box2D units. */
void BindPhysicsComp( sol::state& lua )
{
	sol::usertype<PhysicsComponent> comp = lua[ "PhysicsComp" ];

	comp[ "getPosition" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		if ( !body.IsValid() )
			return glm::vec2{ 0.f };

		return GetUnits().ToPixels( body.GetPosition() );
	};

	comp[ "getAngle" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() ? body.GetRotation().GetAngle() : 0.f;
	};

	comp[ "getMass" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() ? body.GetMass() : 0.f;
	};

	comp[ "isAwake" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() && body.IsAwake();
	};

	comp[ "setAwake" ] = []( PhysicsComponent& pc, bool awake ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.SetAwake( awake );
	};

	comp[ "isEnabled" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() && body.IsEnabled();
	};

	comp[ "setEnabled" ] = []( PhysicsComponent& pc, bool enabled ) {
		const auto body = pc.GetBody();
		if ( !body.IsValid() )
			return;

		if ( enabled )
			body.Enable();
		else
			body.Disable();
	};

	comp[ "setSleepEnabled" ] = []( PhysicsComponent& pc, bool enabled ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.EnableSleeping( enabled );
	};

	// Recycled resting contacts skip pre-solve. setOnPreSolve turns recycling off for its own body already.
	comp[ "setContactRecycling" ] = []( PhysicsComponent& pc, bool enabled ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.EnableContactRecycling( enabled );
	};

	comp[ "setSleepThreshold" ] = []( PhysicsComponent& pc, float threshold ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.SetSleepThreshold( threshold );
	};

	comp[ "setLinearDamping" ] = []( PhysicsComponent& pc, float damping ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.SetLinearDamping( damping );
	};

	comp[ "getLinearDamping" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() ? body.GetLinearDamping() : 0.f;
	};

	comp[ "setAngularDamping" ] = []( PhysicsComponent& pc, float damping ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.SetAngularDamping( damping );
	};

	comp[ "getAngularDamping" ] = []( PhysicsComponent& pc ) {
		const auto body = pc.GetBody();
		return body.IsValid() ? body.GetAngularDamping() : 0.f;
	};

	// Locks movement on an axis or rotation, the arguments are linearX, linearY and rotation
	comp[ "lockMotion" ] = []( PhysicsComponent& pc, bool linearX, bool linearY, bool rotation ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.SetMotionLocks( jade::b2d::MotionLocks{ linearX, linearY, rotation } );
	};

	// Force at a point (pixels), it also creates torque
	comp[ "applyForce" ] = []( PhysicsComponent& pc, const glm::vec2& force, const glm::vec2& pointPixels ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
		{
			body.ApplyForce( jade::b2d::Vec2{ force.x, force.y }, GetUnits().ToWorld( pointPixels ), true );
		}
	};

	comp[ "applyTorque" ] = []( PhysicsComponent& pc, float torque ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
			body.ApplyTorque( torque, true );
	};

	// Impulse at a point (pixels), it also creates spin
	comp[ "applyImpulseAtPoint" ] = []( PhysicsComponent& pc, const glm::vec2& impulse, const glm::vec2& pointPixels ) {
		if ( const auto body = pc.GetBody(); body.IsValid() )
		{
			body.ApplyLinearImpulse( jade::b2d::Vec2{ impulse.x, impulse.y }, GetUnits().ToWorld( pointPixels ), true );
		}
	};

	// Drives a kinematic body to a position (pixels) and angle over the given time, good for moving platforms
	comp[ "moveTo" ] = []( PhysicsComponent& pc, const glm::vec2& positionPixels, float angle, float timeStep ) {
		const auto body = pc.GetBody();
		if ( !body.IsValid() )
			return;

		const jade::b2d::Transform target{ GetUnits().ToWorld( positionPixels ), jade::b2d::Rot::FromAngle( angle ) };
		body.SetTargetTransform( target, timeStep, true );
	};

	comp[ "setFriction" ] = []( PhysicsComponent& pc, float friction ) {
		if ( const auto shape = pc.GetShape(); shape.IsValid() )
			shape.SetFriction( friction );
	};

	comp[ "getFriction" ] = []( PhysicsComponent& pc ) {
		const auto shape = pc.GetShape();
		return shape.IsValid() ? shape.GetFriction() : 0.f;
	};

	comp[ "setRestitution" ] = []( PhysicsComponent& pc, float restitution ) {
		if ( const auto shape = pc.GetShape(); shape.IsValid() )
			shape.SetRestitution( restitution );
	};

	comp[ "getRestitution" ] = []( PhysicsComponent& pc ) {
		const auto shape = pc.GetShape();
		return shape.IsValid() ? shape.GetRestitution() : 0.f;
	};

	comp[ "setDensity" ] = []( PhysicsComponent& pc, float density ) {
		if ( const auto shape = pc.GetShape(); shape.IsValid() )
			shape.SetDensity( density, true );
	};

	// Surface speed along the shape in meters per second. Touching bodies are carried along, like a conveyor
	comp[ "setConveyorSpeed" ] = []( PhysicsComponent& pc, float speed ) {
		const auto shape = pc.GetShape();
		if ( !shape.IsValid() )
			return;

		auto material = shape.GetSurfaceMaterial();
		material.tangentSpeed = speed;
		shape.SetSurfaceMaterial( material );
	};

	comp[ "setRollingResistance" ] = []( PhysicsComponent& pc, float resistance ) {
		const auto shape = pc.GetShape();
		if ( !shape.IsValid() )
			return;

		auto material = shape.GetSurfaceMaterial();
		material.rollingResistance = resistance;
		shape.SetSurfaceMaterial( material );
	};

	// Air drag and lift from a wind velocity (meters per second), call it every frame
	comp[ "applyWind" ] = []( PhysicsComponent& pc, const glm::vec2& wind, float drag, float lift ) {
		const auto shape = pc.GetShape();
		const auto body = pc.GetBody();
		if ( !shape.IsValid() || !body.IsValid() )
			return;

		// Box2D 3.2 reads the body state before it wakes the body, so wake first and let calm sleepers sleep
		if ( !body.IsAwake() )
		{
			if ( wind.x == 0.f && wind.y == 0.f )
				return;

			body.SetAwake( true );
		}

		shape.ApplyWind( jade::b2d::Vec2{ wind.x, wind.y }, drag, lift, true );
	};

	// The shapes that overlap this sensor right now, as a list of ObjectData
	comp[ "getSensorOverlaps" ] = []( PhysicsComponent& pc, sol::this_state s ) {
		const auto shape = pc.GetShape();
		if ( !shape.IsValid() || !shape.IsSensor() )
			return MakeObjectDataTable( s, {} );

		return MakeObjectDataTable( s, shape.GetSensorOverlaps() );
	};

	// Lower and upper corner of the body bounds in pixels
	comp[ "getBounds" ] = []( PhysicsComponent& pc, sol::this_state s ) {
		sol::state_view lua{ s };
		auto result = lua.create_table();

		const auto body = pc.GetBody();
		if ( !body.IsValid() )
			return result;

		const auto units = GetUnits();
		const auto bounds = body.ComputeBounds();
		result[ "lower" ] = units.ToPixels( bounds.lower );
		result[ "upper" ] = units.ToPixels( bounds.upper );
		return result;
	};
}

/* Physics table */
void BindPhysics( sol::state& lua, WorldAccess access )
{
	auto physics = lua.create_named_table( "Physics" );

	physics.set_function( "pixelsPerMeter", [] { return 1.f / GetUnits().pixelsToMeters; } );
	physics.set_function( "toPixels", []( const glm::vec2& meters ) {
		return GetUnits().ToPixels( jade::b2d::Vec2{ meters.x, meters.y } );
	} );
	physics.set_function( "toWorld", []( const glm::vec2& pixels ) {
		const auto world = GetUnits().ToWorld( pixels );
		return glm::vec2{ world.x, world.y };
	} );

	physics.set_function( "isValid", [ access ] { return access.Get() != nullptr; } );

	physics.set_function( "getGravity", [ access ] {
		auto* pWorld = access.Get();
		if ( !pWorld )
			return glm::vec2{ 0.f };

		const auto gravity = pWorld->GetRef().GetGravity();
		return glm::vec2{ gravity.x, gravity.y };
	} );

	physics.set_function( "setGravity", [ access ]( const glm::vec2& gravity ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().SetGravity( jade::b2d::Vec2{ gravity.x, gravity.y } );
	} );

	physics.set_function( "getSubSteps", [ access ] {
		auto* pWorld = access.Get();
		return pWorld ? pWorld->GetSubStepCount() : 0;
	} );

	physics.set_function( "setSubSteps", [ access ]( int count ) {
		if ( auto* pWorld = access.Get() )
			pWorld->SetSubStepCount( count );
	} );

	physics.set_function( "enableSleeping", [ access ]( bool enable ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().EnableSleeping( enable );
	} );

	physics.set_function( "enableContinuous", [ access ]( bool enable ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().EnableContinuous( enable );
	} );

	physics.set_function( "enableWarmStarting", [ access ]( bool enable ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().EnableWarmStarting( enable );
	} );

	physics.set_function( "setMaxLinearSpeed", [ access ]( float speed ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().SetMaxLinearSpeed( speed );
	} );

	physics.set_function( "setRestitutionThreshold", [ access ]( float speed ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().SetRestitutionThreshold( speed );
	} );

	// Contacts faster than this speed (m/s) report hit events to onHit
	physics.set_function( "setHitEventThreshold", [ access ]( float speed ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().SetHitEventThreshold( speed );
	} );

	physics.set_function( "setContactTuning", [ access ]( float hertz, float dampingRatio, float pushSpeed ) {
		if ( auto* pWorld = access.GetIdle() )
			pWorld->GetRef().SetContactTuning( jade::b2d::ContactTuning{ hertz, dampingRatio, pushSpeed } );
	} );

	physics.set_function( "getCounters", [ access ]( sol::this_state s ) {
		sol::state_view view{ s };
		auto result = view.create_table();

		auto* pWorld = access.Get();
		if ( !pWorld )
			return result;

		const auto counters = pWorld->GetRef().GetCounters();
		result[ "bodies" ] = counters.bodyCount;
		result[ "shapes" ] = counters.shapeCount;
		result[ "contacts" ] = counters.contactCount;
		result[ "joints" ] = counters.jointCount;
		result[ "islands" ] = counters.islandCount;
		result[ "awake" ] = pWorld->GetRef().GetAwakeBodyCount();
		return result;
	} );

	// Times of the last step in milliseconds
	physics.set_function( "getProfile", [ access ]( sol::this_state s ) {
		sol::state_view view{ s };
		auto result = view.create_table();

		auto* pWorld = access.Get();
		if ( !pWorld )
			return result;

		const auto profile = pWorld->GetRef().GetProfile();
		result[ "step" ] = profile.step;
		result[ "collide" ] = profile.collide;
		result[ "solve" ] = profile.solve;
		return result;
	} );

	// Closest hit of a ray from p1 to p2 (pixels). Returns nil, or { data, entityID, tag, group, point, normal,
	// fraction }. The optional mask is a category bit mask.
	physics.set_function(
		"castRay",
		[ access ](
			const glm::vec2& p1, const glm::vec2& p2, sol::optional<double> mask, sol::this_state s ) -> sol::object {
			auto* pWorld = access.GetIdle();
			if ( !pWorld )
				return MakeNil( s );

			const auto units = GetUnits();
			const auto origin = units.ToWorld( p1 );
			const auto translation = units.ToWorld( p2 ) - origin;
			if ( translation.x == 0.f && translation.y == 0.f )
				return MakeNil( s );

			const auto ray = pWorld->GetRef().CastRayClosest( origin, translation, MakeFilter( mask ) );
			if ( !ray.hit )
				return MakeNil( s );

			return sol::make_object( s,
									 MakeHitTable( s, units, { ray.shapeId, ray.point, ray.normal, ray.fraction } ) );
		} );

	// Every shape the ray crosses, nearest first
	physics.set_function(
		"castRayAll",
		[ access ]( const glm::vec2& p1, const glm::vec2& p2, sol::optional<double> mask, sol::this_state s ) {
			sol::state_view view{ s };
			auto result = view.create_table();

			auto* pWorld = access.GetIdle();
			if ( !pWorld )
				return result;

			const auto units = GetUnits();
			const auto origin = units.ToWorld( p1 );
			const auto translation = units.ToWorld( p2 ) - origin;
			if ( translation.x == 0.f && translation.y == 0.f )
				return result;

			std::vector<HitRecord> hits{};
			pWorld->GetRef().CastRay( origin, translation, MakeFilter( mask ), [ & ]( const jade::b2d::CastHit& hit ) {
				hits.push_back( { hit.shapeId, hit.point, hit.normal, hit.fraction } );
				// Keep going, do not clip the ray
				return 1.f;
			} );

			std::sort( hits.begin(), hits.end(), []( const HitRecord& a, const HitRecord& b ) {
				return a.fraction < b.fraction;
			} );

			int index{ 1 };
			for ( const auto& hit : hits )
				result[ index++ ] = MakeHitTable( s, units, hit );

			return result;
		} );

	// Shapes whose bounds overlap the box. Returns a list of ObjectData
	physics.set_function(
		"overlapBox",
		[ access ]( const glm::vec2& lower, const glm::vec2& upper, sol::optional<double> mask, sol::this_state s ) {
			auto* pWorld = access.GetIdle();
			if ( !pWorld )
				return MakeObjectDataTable( s, {} );

			const auto units = GetUnits();
			const jade::b2d::AABB aabb{ units.ToWorld( lower ), units.ToWorld( upper ) };
			if ( !aabb.IsValid() )
				return MakeObjectDataTable( s, {} );

			std::vector<jade::b2d::ShapeId> shapes{};
			pWorld->GetRef().OverlapAABB( aabb, MakeFilter( mask ), [ & ]( jade::b2d::ShapeId shapeId ) {
				shapes.push_back( shapeId );
				return true;
			} );

			return MakeObjectDataTable( s, shapes );
		} );

	// Shapes that really overlap a circle (pixels). Returns a list of ObjectData
	physics.set_function(
		"overlapCircle",
		[ access ]( const glm::vec2& center, float radius, sol::optional<double> mask, sol::this_state s ) {
			auto* pWorld = access.GetIdle();
			if ( !pWorld || radius < 0.f )
				return MakeObjectDataTable( s, {} );

			const auto units = GetUnits();
			const auto proxy = jade::b2d::ShapeProxy::FromCircle(
				jade::b2d::Circle{ .center = units.ToWorld( center ), .radius = units.Length( radius ) } );

			std::vector<jade::b2d::ShapeId> shapes{};
			pWorld->GetRef().OverlapShape( proxy, MakeFilter( mask ), [ & ]( jade::b2d::ShapeId shapeId ) {
				shapes.push_back( shapeId );
				return true;
			} );

			return MakeObjectDataTable( s, shapes );
		} );

	// Sweeps a circle from center to endCenter (pixels) and returns the first hit like castRay, or nil
	physics.set_function( "castCircle",
						  [ access ]( const glm::vec2& center,
									  float radius,
									  const glm::vec2& endCenter,
									  sol::optional<double>
										  mask,
									  sol::this_state s ) -> sol::object {
							  auto* pWorld = access.GetIdle();
							  if ( !pWorld || radius < 0.f )
								  return MakeNil( s );

							  const auto units = GetUnits();
							  const auto origin = units.ToWorld( center );
							  const auto translation = units.ToWorld( endCenter ) - origin;
							  const auto proxy = jade::b2d::ShapeProxy::FromCircle(
								  jade::b2d::Circle{ .center = origin, .radius = units.Length( radius ) } );

							  std::optional<HitRecord> closest{};
							  pWorld->GetRef().CastShape(
								  proxy, translation, MakeFilter( mask ), [ & ]( const jade::b2d::CastHit& hit ) {
									  if ( !closest || hit.fraction < closest->fraction )
										  closest = HitRecord{ hit.shapeId, hit.point, hit.normal, hit.fraction };

									  // Clip the cast so the next hits must be closer
									  return hit.fraction;
								  } );

							  if ( !closest )
								  return MakeNil( s );

							  return sol::make_object( s, MakeHitTable( s, units, *closest ) );
						  } );

	// Radial impulse on nearby dynamic bodies. Distances are pixels, the impulse is per unit of perimeter
	physics.set_function(
		"explode",
		[ access ]( const glm::vec2& center, float radius, float falloff, float impulse, sol::optional<double> mask ) {
			auto* pWorld = access.GetIdle();
			if ( !pWorld )
				return;

			const auto units = GetUnits();
			auto def = jade::b2d::ExplosionDef::Default();
			def.maskBits = MaskOrAll( mask );
			def.position = units.ToWorld( center );
			def.radius = units.Length( radius );
			def.falloff = units.Length( falloff );
			def.impulsePerLength = impulse;
			pWorld->GetRef().Explode( def );
		} );
}

/* Joints */
struct JointHandle
{
	jade::b2d::JointRef ref{};
};

const char* JointTypeName( jade::b2d::JointType type )
{
	switch ( type )
	{
	case jade::b2d::JointType::Distance: return "distance";
	case jade::b2d::JointType::Filter: return "filter";
	case jade::b2d::JointType::Motor: return "motor";
	case jade::b2d::JointType::Mover: return "mover";
	case jade::b2d::JointType::Pogo: return "pogo";
	case jade::b2d::JointType::Prismatic: return "prismatic";
	case jade::b2d::JointType::Revolute: return "revolute";
	case jade::b2d::JointType::Weld: return "weld";
	case jade::b2d::JointType::Wheel: return "wheel";
	default: break;
	}

	return "unknown";
}

// Runs the function on the typed handle when the joint is of that type
template <typename Ref, typename Fn>
bool WithJoint( const JointHandle& handle, Fn&& fn )
{
	if ( auto typed = handle.ref.As<Ref>() )
	{
		fn( *typed );
		return true;
	}

	return false;
}

// Tries each joint type in order and stops at the first one that matches
template <typename... Refs, typename Fn>
bool WithAny( const JointHandle& handle, Fn&& fn )
{
	return ( WithJoint<Refs>( handle, fn ) || ... );
}

template <typename T>
T Opt( const sol::optional<sol::table>& opts, const char* key, T fallback )
{
	if ( !opts )
		return fallback;

	return ( *opts )[ key ].get_or( fallback );
}

jade::b2d::Vec2 OptVec( const sol::optional<sol::table>& opts, const char* key, jade::b2d::Vec2 fallback )
{
	if ( !opts )
		return fallback;

	if ( sol::optional<glm::vec2> value = ( *opts )[ key ] )
		return jade::b2d::Vec2{ value->x, value->y };

	return fallback;
}

// A frame in body space, the axis angle is a world angle so both bodies agree on the joint axis
jade::b2d::Transform MakeFrame( jade::b2d::BodyRef body, jade::b2d::Vec2 worldPoint, float axisAngle )
{
	jade::b2d::Transform frame{};
	frame.p = body.GetLocalPoint( worldPoint );
	frame.q = jade::b2d::Rot::FromAngle( axisAngle - body.GetRotation().GetAngle() );
	return frame;
}

struct JointSetup
{
	jade::b2d::JointDef base{};
	jade::b2d::BodyRef bodyA{};
	jade::b2d::BodyRef bodyB{};
	bool bValid{ false };
};

JointSetup MakeJointSetup( PhysicsComponent& a, PhysicsComponent& b, const jade::b2d::Vec2& worldAnchorA,
						   const jade::b2d::Vec2& worldAnchorB, float axisAngle, const sol::optional<sol::table>& opts )
{
	JointSetup setup{};
	setup.bodyA = a.GetBody();
	setup.bodyB = b.GetBody();

	if ( !setup.bodyA.IsValid() || !setup.bodyB.IsValid() )
	{
		SCION_ERROR( "Failed to create the joint - a body is not valid." );
		return setup;
	}

	setup.base.bodyA = setup.bodyA.GetId();
	setup.base.bodyB = setup.bodyB.GetId();
	setup.base.localFrameA = MakeFrame( setup.bodyA, worldAnchorA, axisAngle );
	setup.base.localFrameB = MakeFrame( setup.bodyB, worldAnchorB, axisAngle );
	setup.base.collideConnected = Opt( opts, "collideConnected", false );
	setup.base.constraintHertz = Opt( opts, "constraintHertz", setup.base.constraintHertz );
	setup.base.constraintDampingRatio = Opt( opts, "constraintDamping", setup.base.constraintDampingRatio );
	setup.bValid = true;
	return setup;
}

template <typename Ref>
sol::optional<JointHandle> FinishJoint( const jade::b2d::Result<Ref>& result )
{
	if ( !result )
	{
		SCION_ERROR( "Failed to create the joint - {}", jade::b2d::ToString( result.error() ) );
		return sol::nullopt;
	}

	return JointHandle{ jade::b2d::JointRef{ result->GetId() } };
}

void BindJointHandle( sol::state& lua )
{
	using namespace jade::b2d;

	lua.new_usertype<JointHandle>(
		"Joint",
		sol::no_constructor,
		"isValid",
		[]( const JointHandle& h ) { return h.ref.IsValid(); },
		"destroy",
		[]( JointHandle& h ) {
			if ( h.ref.IsValid() )
				h.ref.Destroy();
			h.ref = JointRef{};
		},
		"getType",
		[]( const JointHandle& h ) {
			return std::string{ h.ref.IsValid() ? JointTypeName( h.ref.GetType() ) : "none" };
		},
		"wake",
		[]( const JointHandle& h ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
		},
		// Force and torque the joint applied in the last step (Box2D units)
		"getForce",
		[]( const JointHandle& h ) {
			if ( !h.ref.IsValid() )
				return glm::vec2{ 0.f };

			const auto force = h.ref.GetConstraintForce();
			return glm::vec2{ force.x, force.y };
		},
		"getTorque",
		[]( const JointHandle& h ) { return h.ref.IsValid() ? h.ref.GetConstraintTorque() : 0.f; },
		// How far the joint is from satisfying its constraint, in pixels and radians
		"getLinearSeparation",
		[]( const JointHandle& h ) {
			return h.ref.IsValid() ? GetUnits().ToPixelLength( h.ref.GetLinearSeparation() ) : 0.f;
		},
		"getAngularSeparation",
		[]( const JointHandle& h ) { return h.ref.IsValid() ? h.ref.GetAngularSeparation() : 0.f; },
		"setCollideConnected",
		[]( const JointHandle& h, bool collide ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			if ( h.ref.IsValid() )
				h.ref.SetCollideConnected( collide );
		},
		"enableLimit",
		[]( const JointHandle& h, bool enable ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>(
				h, [ & ]( auto j ) { j.EnableLimit( enable ); } );
		},
		// Revolute limits are radians, the others are pixels
		"setLimits",
		[]( const JointHandle& h, float lower, float upper ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			const auto units = GetUnits();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>( h, [ & ]( auto j ) {
				if constexpr ( std::is_same_v<decltype( j ), RevoluteJointRef> )
					j.SetLimits( lower, upper );
				else
					j.SetLimits( units.Length( lower ), units.Length( upper ) );
			} );
		},
		"enableMotor",
		[]( const JointHandle& h, bool enable ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>(
				h, [ & ]( auto j ) { j.EnableMotor( enable ); } );
		},
		// Radians per second for revolute and wheel, meters per second for prismatic and distance
		"setMotorSpeed",
		[]( const JointHandle& h, float speed ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>(
				h, [ & ]( auto j ) { j.SetTargetMotorSpeed( speed ); } );
		},
		// Torque for revolute and wheel, force for prismatic and distance
		"setMaxMotor",
		[]( const JointHandle& h, float maximum ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>( h, [ & ]( auto j ) {
				using T = decltype( j );
				if constexpr ( std::is_same_v<T, RevoluteJointRef> || std::is_same_v<T, WheelJointRef> )
					j.SetMaxMotorTorque( maximum );
				else
					j.SetMaxMotorForce( maximum );
			} );
		},
		"getMotorLoad",
		[]( const JointHandle& h ) {
			float load{ 0.f };
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>( h, [ & ]( auto j ) {
				using T = decltype( j );
				if constexpr ( std::is_same_v<T, RevoluteJointRef> || std::is_same_v<T, WheelJointRef> )
					load = j.GetCurrentMotorTorque();
				else
					load = j.GetCurrentMotorForce();
			} );
			return load;
		},
		"enableSpring",
		[]( const JointHandle& h, bool enable ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef>(
				h, [ & ]( auto j ) { j.EnableSpring( enable ); } );
		},
		// Stiffness in hertz and damping ratio (1 is critical)
		"setSpring",
		[]( const JointHandle& h, float hertz, float damping ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<RevoluteJointRef, PrismaticJointRef, WheelJointRef, DistanceJointRef, PogoJointRef>(
				h, [ & ]( auto j ) {
					j.SetSpringHertz( hertz );
					j.SetSpringDampingRatio( damping );
				} );
		},
		// Distance and pogo rest length and current length in pixels
		"setLength",
		[]( const JointHandle& h, float length ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<DistanceJointRef, PogoJointRef>(
				h, [ & ]( auto j ) { j.SetRestLength( GetUnits().Length( length ) ); } );
		},
		"getLength",
		[]( const JointHandle& h ) {
			float length{ 0.f };
			WithAny<DistanceJointRef, PogoJointRef>(
				h, [ & ]( auto j ) { length = GetUnits().ToPixelLength( j.GetCurrentLength() ); } );
			return length;
		},
		// Revolute angle in radians
		"getAngle",
		[]( const JointHandle& h ) {
			float angle{ 0.f };
			WithJoint<RevoluteJointRef>( h, [ & ]( auto j ) { angle = j.GetCurrentAngle(); } );
			return angle;
		},
		"setTargetAngle",
		[]( const JointHandle& h, float angle ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<RevoluteJointRef>( h, [ & ]( auto j ) { j.SetTargetAngle( angle ); } );
		},
		// Prismatic slide distance in pixels
		"setTargetTranslation",
		[]( const JointHandle& h, float translation ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<PrismaticJointRef>(
				h, [ & ]( auto j ) { j.SetTargetTranslation( GetUnits().Length( translation ) ); } );
		},
		"getTranslation",
		[]( const JointHandle& h ) {
			float translation{ 0.f };
			WithJoint<PrismaticJointRef>(
				h, [ & ]( auto j ) { translation = GetUnits().ToPixelLength( j.GetCurrentTranslation() ); } );
			return translation;
		},
		// Revolute radians per second, prismatic meters per second
		"getSpeed",
		[]( const JointHandle& h ) {
			float speed{ 0.f };
			WithAny<RevoluteJointRef, PrismaticJointRef>( h, [ & ]( auto j ) { speed = j.GetCurrentSpeed(); } );
			return speed;
		},
		// Weld joint softness, zero hertz is rigid
		"setWeldSpring",
		[]( const JointHandle& h, float linearHertz, float angularHertz, float linearDamping, float angularDamping ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<WeldJointRef>( h, [ & ]( auto j ) {
				j.SetLinearHertz( linearHertz );
				j.SetAngularHertz( angularHertz );
				j.SetLinearDampingRatio( linearDamping );
				j.SetAngularDampingRatio( angularDamping );
			} );
		},
		// Motor and mover joints, the target velocity in meters per second
		"setTargetVelocity",
		[]( const JointHandle& h, const glm::vec2& velocity ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithAny<MotorJointRef, MoverJointRef>(
				h, [ & ]( auto j ) { j.SetLinearVelocity( Vec2{ velocity.x, velocity.y } ); } );
		},
		"setTargetAngularVelocity",
		[]( const JointHandle& h, float velocity ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<MotorJointRef>( h, [ & ]( auto j ) { j.SetAngularVelocity( velocity ); } );
		},
		// Strongest force the motor or mover joint may use, the mover takes a force per axis
		"setMaxForce",
		[]( const JointHandle& h, float forceX, sol::optional<float> forceY ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<MotorJointRef>( h, [ & ]( auto j ) { j.SetMaxVelocityForce( forceX ); } );
			WithJoint<MoverJointRef>(
				h, [ & ]( auto j ) { j.SetMaxVelocityForce( Vec2{ forceX, forceY.value_or( forceX ) } ); } );
		},
		"setMaxTorque",
		[]( const JointHandle& h, float torque ) {
			if ( h.ref.IsValid() )
				h.ref.WakeBodies();
			WithJoint<MotorJointRef>( h, [ & ]( auto j ) { j.SetMaxVelocityTorque( torque ); } );
		} );
}

/*
 * Joints.revolute( a, b, anchor, opts )
 * a and b are PhysicsComp values, anchor is a pixel position. Every opts key is optional.
 */
void BindJoints( sol::state& lua )
{
	using namespace jade::b2d;

	BindJointHandle( lua );

	auto joints = lua.create_named_table( "Joints" );

	// Hinge. opts: enableLimit, lower, upper, enableMotor, motorSpeed, maxMotorTorque, enableSpring, hertz, damping,
	// targetAngle
	joints.set_function(
		"revolute",
		[]( PhysicsComponent& a, PhysicsComponent& b, const glm::vec2& anchor, sol::optional<sol::table> opts ) {
			const auto world = GetUnits().ToWorld( anchor );
			auto setup = MakeJointSetup( a, b, world, world, 0.f, opts );
			if ( !setup.bValid )
				return sol::optional<JointHandle>{ sol::nullopt };

			auto def = RevoluteJointDef::Default();
			def.base = setup.base;
			def.enableLimit = Opt( opts, "enableLimit", false );
			def.lowerAngle = Opt( opts, "lower", 0.f );
			def.upperAngle = Opt( opts, "upper", 0.f );
			def.enableMotor = Opt( opts, "enableMotor", false );
			def.motorSpeed = Opt( opts, "motorSpeed", 0.f );
			def.maxMotorTorque = Opt( opts, "maxMotorTorque", 0.f );
			def.enableSpring = Opt( opts, "enableSpring", false );
			def.hertz = Opt( opts, "hertz", 0.f );
			def.dampingRatio = Opt( opts, "damping", 0.f );
			def.targetAngle = Opt( opts, "targetAngle", 0.f );

			return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
		} );

	// Spring or rod between two anchors. opts: length (pixels), enableSpring, hertz, damping, enableLimit, minLength,
	// maxLength, enableMotor, motorSpeed, maxMotorForce
	joints.set_function( "distance",
						 []( PhysicsComponent& a,
							 PhysicsComponent& b,
							 const glm::vec2& anchorA,
							 const glm::vec2& anchorB,
							 sol::optional<sol::table>
								 opts ) {
							 const auto units = GetUnits();
							 const auto worldA = units.ToWorld( anchorA );
							 const auto worldB = units.ToWorld( anchorB );
							 auto setup = MakeJointSetup( a, b, worldA, worldB, 0.f, opts );
							 if ( !setup.bValid )
								 return sol::optional<JointHandle>{ sol::nullopt };

							 const auto between = worldB - worldA;
							 const auto current = std::sqrt( between.x * between.x + between.y * between.y );

							 auto def = DistanceJointDef::Default();
							 def.base = setup.base;
							 def.length = Opt( opts, "length", 0.f );
							 def.length = def.length > 0.f ? units.Length( def.length ) : current;
							 // Box2D needs a positive rest length, anchors on the same spot give zero
							 def.length = std::max( def.length, MIN_REST_LENGTH );
							 def.enableSpring = Opt( opts, "enableSpring", false );
							 def.hertz = Opt( opts, "hertz", 0.f );
							 def.dampingRatio = Opt( opts, "damping", 0.f );
							 def.enableLimit = Opt( opts, "enableLimit", false );
							 def.minLength = units.Length( Opt( opts, "minLength", 0.f ) );
							 def.maxLength = units.Length( Opt( opts, "maxLength", 100000.f ) );
							 def.enableMotor = Opt( opts, "enableMotor", false );
							 def.motorSpeed = Opt( opts, "motorSpeed", 0.f );
							 def.maxMotorForce = Opt( opts, "maxMotorForce", 0.f );

							 return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
						 } );

	// Slider along an axis angle (radians, 0 is +x). opts: enableLimit, lower, upper (pixels), enableMotor, motorSpeed,
	// maxMotorForce, enableSpring, hertz, damping, targetTranslation (pixels)
	joints.set_function( "prismatic",
						 []( PhysicsComponent& a,
							 PhysicsComponent& b,
							 const glm::vec2& anchor,
							 float axisAngle,
							 sol::optional<sol::table>
								 opts ) {
							 const auto units = GetUnits();
							 const auto world = units.ToWorld( anchor );
							 auto setup = MakeJointSetup( a, b, world, world, axisAngle, opts );
							 if ( !setup.bValid )
								 return sol::optional<JointHandle>{ sol::nullopt };

							 auto def = PrismaticJointDef::Default();
							 def.base = setup.base;
							 def.enableLimit = Opt( opts, "enableLimit", false );
							 def.lowerTranslation = units.Length( Opt( opts, "lower", 0.f ) );
							 def.upperTranslation = units.Length( Opt( opts, "upper", 0.f ) );
							 def.enableMotor = Opt( opts, "enableMotor", false );
							 def.motorSpeed = Opt( opts, "motorSpeed", 0.f );
							 def.maxMotorForce = Opt( opts, "maxMotorForce", 0.f );
							 def.enableSpring = Opt( opts, "enableSpring", false );
							 def.hertz = Opt( opts, "hertz", 0.f );
							 def.dampingRatio = Opt( opts, "damping", 0.f );
							 def.targetTranslation = units.Length( Opt( opts, "targetTranslation", 0.f ) );

							 return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
						 } );

	// Glues two bodies. opts: linearHertz, angularHertz, linearDamping, angularDamping (zero hertz is rigid)
	joints.set_function(
		"weld",
		[]( PhysicsComponent& a, PhysicsComponent& b, const glm::vec2& anchor, sol::optional<sol::table> opts ) {
			const auto world = GetUnits().ToWorld( anchor );
			auto setup = MakeJointSetup( a, b, world, world, 0.f, opts );
			if ( !setup.bValid )
				return sol::optional<JointHandle>{ sol::nullopt };

			auto def = WeldJointDef::Default();
			def.base = setup.base;
			def.linearHertz = Opt( opts, "linearHertz", 0.f );
			def.angularHertz = Opt( opts, "angularHertz", 0.f );
			def.linearDampingRatio = Opt( opts, "linearDamping", 0.f );
			def.angularDampingRatio = Opt( opts, "angularDamping", 0.f );

			return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
		} );

	// Spinning wheel on a suspension axis (radians, 0 is +x). opts: enableSpring, hertz, damping, enableLimit, lower,
	// upper (pixels), enableMotor, motorSpeed, maxMotorTorque
	joints.set_function( "wheel",
						 []( PhysicsComponent& a,
							 PhysicsComponent& b,
							 const glm::vec2& anchor,
							 float axisAngle,
							 sol::optional<sol::table>
								 opts ) {
							 const auto units = GetUnits();
							 const auto world = units.ToWorld( anchor );
							 auto setup = MakeJointSetup( a, b, world, world, axisAngle, opts );
							 if ( !setup.bValid )
								 return sol::optional<JointHandle>{ sol::nullopt };

							 auto def = WheelJointDef::Default();
							 def.base = setup.base;
							 def.enableSpring = Opt( opts, "enableSpring", true );
							 def.hertz = Opt( opts, "hertz", 1.f );
							 def.dampingRatio = Opt( opts, "damping", 0.7f );
							 def.enableLimit = Opt( opts, "enableLimit", false );
							 def.lowerTranslation = units.Length( Opt( opts, "lower", 0.f ) );
							 def.upperTranslation = units.Length( Opt( opts, "upper", 0.f ) );
							 def.enableMotor = Opt( opts, "enableMotor", false );
							 def.motorSpeed = Opt( opts, "motorSpeed", 0.f );
							 def.maxMotorTorque = Opt( opts, "maxMotorTorque", 0.f );

							 return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
						 } );

	// Drives the relative velocity or position of b to a, with zero velocity it acts like top down friction.
	// opts: linearVelocity (vec2), maxVelocityForce, angularVelocity, maxVelocityTorque, linearHertz, linearDamping,
	// maxSpringForce, angularHertz, angularDamping, maxSpringTorque
	joints.set_function( "motor", []( PhysicsComponent& a, PhysicsComponent& b, sol::optional<sol::table> opts ) {
		const auto posA = a.GetBody().IsValid() ? a.GetBody().GetPosition() : Vec2{};
		const auto posB = b.GetBody().IsValid() ? b.GetBody().GetPosition() : Vec2{};
		auto setup = MakeJointSetup( a, b, posA, posB, 0.f, opts );
		if ( !setup.bValid )
			return sol::optional<JointHandle>{ sol::nullopt };

		auto def = MotorJointDef::Default();
		def.base = setup.base;
		def.linearVelocity = OptVec( opts, "linearVelocity", Vec2{} );
		def.maxVelocityForce = Opt( opts, "maxVelocityForce", 0.f );
		def.angularVelocity = Opt( opts, "angularVelocity", 0.f );
		def.maxVelocityTorque = Opt( opts, "maxVelocityTorque", 0.f );
		def.linearHertz = Opt( opts, "linearHertz", 0.f );
		def.linearDampingRatio = Opt( opts, "linearDamping", 0.f );
		def.maxSpringForce = Opt( opts, "maxSpringForce", 0.f );
		def.angularHertz = Opt( opts, "angularHertz", 0.f );
		def.angularDampingRatio = Opt( opts, "angularDamping", 0.f );
		def.maxSpringTorque = Opt( opts, "maxSpringTorque", 0.f );

		return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
	} );

	// Moves a dynamic character with velocity commands, a is usually a static body.
	// opts: linearVelocity (vec2), maxVelocityForce (vec2)
	joints.set_function( "mover", []( PhysicsComponent& a, PhysicsComponent& b, sol::optional<sol::table> opts ) {
		const auto posA = a.GetBody().IsValid() ? a.GetBody().GetPosition() : Vec2{};
		const auto posB = b.GetBody().IsValid() ? b.GetBody().GetPosition() : Vec2{};
		auto setup = MakeJointSetup( a, b, posA, posB, 0.f, opts );
		if ( !setup.bValid )
			return sol::optional<JointHandle>{ sol::nullopt };

		auto def = MoverJointDef::Default();
		def.base = setup.base;
		def.linearVelocity = OptVec( opts, "linearVelocity", Vec2{} );
		def.maxVelocityForce = OptVec( opts, "maxVelocityForce", Vec2{} );

		return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
	} );

	// Spring that holds a character above the ground. opts: normal (vec2), hertz, damping, restLength (pixels),
	// anchorB (pixels, default is the anchor), maxTension, maxCompression.
	// The length is measured upwards (negative y) from the anchor on a to anchorB on b.
	joints.set_function(
		"pogo",
		[]( PhysicsComponent& a, PhysicsComponent& b, const glm::vec2& anchor, sol::optional<sol::table> opts ) {
			const auto units = GetUnits();
			const auto world = units.ToWorld( anchor );

			// The spring length is measured from the anchor on a to the optional anchorB on b
			glm::vec2 anchorBPixels{ anchor };
			if ( opts )
			{
				if ( sol::optional<glm::vec2> value = ( *opts )[ "anchorB" ] )
					anchorBPixels = *value;
			}

			auto setup = MakeJointSetup( a, b, world, units.ToWorld( anchorBPixels ), PI_UP, opts );
			if ( !setup.bValid )
				return sol::optional<JointHandle>{ sol::nullopt };

			auto def = PogoJointDef::Default();
			def.base = setup.base;
			def.normal = OptVec( opts, "normal", Vec2{ 0.f, -1.f } );
			def.hertz = Opt( opts, "hertz", 0.f );
			def.dampingRatio = Opt( opts, "damping", 0.f );
			def.restLength = units.Length( Opt( opts, "restLength", 0.f ) );
			def.maxTensionForce = Opt( opts, "maxTension", 0.f );
			def.maxCompressionForce = Opt( opts, "maxCompression", 0.f );

			return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
		} );

	// Only turns off collision between two bodies
	joints.set_function( "filter", []( PhysicsComponent& a, PhysicsComponent& b ) {
		const auto posA = a.GetBody().IsValid() ? a.GetBody().GetPosition() : Vec2{};
		const auto posB = b.GetBody().IsValid() ? b.GetBody().GetPosition() : Vec2{};
		auto setup = MakeJointSetup( a, b, posA, posB, 0.f, sol::nullopt );
		if ( !setup.bValid )
			return sol::optional<JointHandle>{ sol::nullopt };

		auto def = FilterJointDef::Default();
		def.base = setup.base;

		return FinishJoint( WorldRef{ setup.bodyA.GetWorldId() }.CreateJoint( def ) );
	} );
}

/*
 * CharacterMover
 * A capsule that is moved by velocity and slides along the world shapes. It is not a rigid body,
 * so it never pushes anything. Gravity is applied by the mover.
 */
class LuaCharacterMover
{
  public:
	LuaCharacterMover( WorldAccess access, const glm::vec2& centerPixels, float radiusPixels, float halfSegmentPixels )
		: m_Access{ access }
	{
		const auto units = GetUnits();
		m_Position = units.ToWorld( centerPixels );
		m_Radius = units.Length( radiusPixels );
		m_HalfSegment = units.Length( halfSegmentPixels );
	}

	void Update( float timeStep, float gravityScale )
	{
		auto* pWorld = m_Access.GetIdle();
		if ( !pWorld || timeStep <= 0.f )
			return;

		const auto world = pWorld->GetRef();
		const auto gravity = world.GetGravity();
		m_Velocity += gravity * ( gravityScale * timeStep );

		const jade::b2d::Vec2 target{ m_Velocity.x * timeStep, m_Velocity.y * timeStep };
		const jade::b2d::QueryFilter filter{ .categoryBits = ALL_BITS, .maskBits = m_Mask };

		// A few passes, each one collects the planes at the new position and solves again
		for ( int pass = 0; pass < MAX_PASSES; ++pass )
		{
			GatherPlanes( world, filter );
			const auto solved = jade::b2d::SolvePlanes( target, m_Planes );

			const auto fraction = world.CastMover( MakeCapsule( m_Position ), solved.delta, filter );
			m_Position += solved.delta * fraction;

			if ( fraction >= 1.f )
				break;
		}

		// Clipping needs the push values the last solve wrote into these planes
		m_Velocity = jade::b2d::ClipVector( m_Velocity, m_Planes );

		GatherPlanes( world, filter );

		// Planes face the mover, up is a negative y normal in the window space
		m_bGrounded = std::any_of( m_Planes.begin(), m_Planes.end(), []( const jade::b2d::CollisionPlane& plane ) {
			return plane.plane.normal.y < -GROUND_NORMAL;
		} );
	}

	void SetVelocity( const glm::vec2& velocity ) { m_Velocity = jade::b2d::Vec2{ velocity.x, velocity.y }; }
	[[nodiscard]] glm::vec2 GetVelocity() const { return glm::vec2{ m_Velocity.x, m_Velocity.y }; }

	void SetPosition( const glm::vec2& pixels ) { m_Position = GetUnits().ToWorld( pixels ); }
	[[nodiscard]] glm::vec2 GetPosition() const { return GetUnits().ToPixels( m_Position ); }

	[[nodiscard]] bool IsGrounded() const { return m_bGrounded; }
	[[nodiscard]] int GetPlaneCount() const { return static_cast<int>( m_Planes.size() ); }
	void SetMask( double mask ) { m_Mask = static_cast<std::uint64_t>( mask ); }

	// Fraction (0 to 1) of a move in pixels the mover can travel before it hits something
	[[nodiscard]] float CastMove( const glm::vec2& pixels ) const
	{
		auto* pWorld = m_Access.GetIdle();
		if ( !pWorld )
			return 1.f;

		const auto units = GetUnits();
		const jade::b2d::Vec2 translation{ pixels.x * units.pixelsToMeters, pixels.y * units.pixelsToMeters };
		return pWorld->GetRef().CastMover(
			MakeCapsule( m_Position ), translation, jade::b2d::QueryFilter{ ALL_BITS, m_Mask } );
	}

  private:
	static constexpr int MAX_PASSES{ 5 };
	static constexpr float GROUND_NORMAL{ 0.7f };

	[[nodiscard]] jade::b2d::Capsule MakeCapsule( jade::b2d::Vec2 position ) const
	{
		return jade::b2d::Capsule{ .center1 = jade::b2d::Vec2{ position.x, position.y - m_HalfSegment },
								   .center2 = jade::b2d::Vec2{ position.x, position.y + m_HalfSegment },
								   .radius = m_Radius };
	}

	void GatherPlanes( jade::b2d::WorldRef world, const jade::b2d::QueryFilter& filter )
	{
		m_Planes.clear();
		world.CollideMover(
			MakeCapsule( m_Position ), filter, [ & ]( jade::b2d::ShapeId, const jade::b2d::PlaneResult& result ) {
				if ( result.hit )
					m_Planes.push_back( jade::b2d::CollisionPlane{ .plane = result.plane } );

				return true;
			} );
	}

  private:
	WorldAccess m_Access;
	jade::b2d::Vec2 m_Position{};
	jade::b2d::Vec2 m_Velocity{};
	float m_Radius{ 0.5f };
	float m_HalfSegment{ 0.5f };
	std::uint64_t m_Mask{ ALL_BITS };
	bool m_bGrounded{ false };
	std::vector<jade::b2d::CollisionPlane> m_Planes;
};

void BindCharacterMover( sol::state& lua, WorldAccess access )
{
	lua.new_usertype<LuaCharacterMover>(
		"CharacterMover",
		sol::call_constructor,
		sol::factories( [ access ]( const glm::vec2& center, float radius, float halfSegment ) {
			return std::make_shared<LuaCharacterMover>( access, center, radius, halfSegment );
		} ),
		"update",
		[]( LuaCharacterMover& mover, float timeStep, sol::optional<float> gravityScale ) {
			mover.Update( timeStep, gravityScale.value_or( 1.f ) );
		},
		"setVelocity",
		&LuaCharacterMover::SetVelocity,
		"getVelocity",
		&LuaCharacterMover::GetVelocity,
		"setPosition",
		&LuaCharacterMover::SetPosition,
		"getPosition",
		&LuaCharacterMover::GetPosition,
		"isGrounded",
		&LuaCharacterMover::IsGrounded,
		"getPlaneCount",
		&LuaCharacterMover::GetPlaneCount,
		"setMask",
		&LuaCharacterMover::SetMask,
		"castMove",
		&LuaCharacterMover::CastMove );
}
} // namespace

void PhysicsWorldBinder::CreateLuaPhysicsWorldBind( sol::state& lua, entt::registry& registry )
{
	WorldAccess access{ registry };

	BindPhysicsAttributes( lua );
	BindPhysicsComp( lua );
	BindPhysics( lua, access );
	BindJoints( lua );
	BindCharacterMover( lua, access );
}
} // namespace Scion::Core::Scripting
