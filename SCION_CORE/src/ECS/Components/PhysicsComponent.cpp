#include "Core/ECS/Components/PhysicsComponent.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/ECS/TypeHash.h"

#include "Physics/ContactListener.h"
#include "Physics/RayCastCallback.h"
#include "Physics/BoxTraceCallback.h"

#include <Logger/Logger.h>

using namespace Scion::Physics;

namespace Scion::Core::ECS
{

PhysicsComponent::PhysicsComponent( const PhysicsAttributes& physicsAttr )
	: m_pUserData{ nullptr }
	, m_pRigidBody{ nullptr }
	, m_Shape{}
	, m_InitialAttribs{ physicsAttr }
{
}

namespace
{
jade::b2d::BodyType ToBodyType( RigidBodyType eType )
{
	switch ( eType )
	{
	case RigidBodyType::STATIC: return jade::b2d::BodyType::Static;
	case RigidBodyType::KINEMATIC: return jade::b2d::BodyType::Kinematic;
	case RigidBodyType::DYNAMIC: return jade::b2d::BodyType::Dynamic;
	default: break;
	}

	return jade::b2d::BodyType::Static;
}

std::shared_ptr<UserData> MakeUserData( const ObjectData& objectData )
{
	auto pUserData = std::make_shared<UserData>();
	pUserData->userData = objectData;
	pUserData->typeId = entt::type_hash<ObjectData>::value();
	return pUserData;
}
} // namespace

void PhysicsComponent::Init( Scion::Physics::PhysicsWorld& pPhysicsWorld, int windowWidth, int windowHeight )
{
	if ( !pPhysicsWorld || !pPhysicsWorld->IsValid() )
	{
		SCION_ERROR( "Failed to initialize the physics component - Physics world is not valid!" );
		return;
	}

	bool bCircle{ m_InitialAttribs.bCircle };

	// Create the body def
	auto bodyDef{ jade::b2d::BodyDef::Default() };
	bodyDef.type = ToBodyType( m_InitialAttribs.eType );
	auto PIXELS_TO_METERS = CoreEngineData::GetInstance().PixelsToMeters();

	// Set the initial position of the body
	bodyDef.position = jade::b2d::Vec2{
		( m_InitialAttribs.position.x + m_InitialAttribs.offset.x - ( windowWidth * 0.5f ) +
		  ( ( bCircle ? m_InitialAttribs.radius : m_InitialAttribs.boxSize.x ) * m_InitialAttribs.scale.x ) * 0.5f ) *
			PIXELS_TO_METERS,
		( m_InitialAttribs.position.y + m_InitialAttribs.offset.y - ( windowHeight * 0.5f ) +
		  ( ( bCircle ? m_InitialAttribs.radius : m_InitialAttribs.boxSize.y ) * m_InitialAttribs.scale.y ) * 0.5f ) *
			PIXELS_TO_METERS };

	// Capsules, polygons and chains are placed by their body origin, there is no half size shift
	const bool bCentered{ m_InitialAttribs.bCapsule || m_InitialAttribs.bChain || !m_InitialAttribs.points.empty() };
	if ( bCentered )
	{
		bodyDef.position = jade::b2d::Vec2{
			( m_InitialAttribs.position.x + m_InitialAttribs.offset.x - ( windowWidth * 0.5f ) ) * PIXELS_TO_METERS,
			( m_InitialAttribs.position.y + m_InitialAttribs.offset.y - ( windowHeight * 0.5f ) ) * PIXELS_TO_METERS };
	}

	bodyDef.rotation = jade::b2d::Rot::FromAngle( m_InitialAttribs.angle );
	bodyDef.linearDamping = m_InitialAttribs.linearDamping;
	bodyDef.angularDamping = m_InitialAttribs.angularDamping;
	bodyDef.isBullet = m_InitialAttribs.bIsBullet;
	bodyDef.gravityScale = m_InitialAttribs.gravityScale;
	bodyDef.motionLocks.angularZ = m_InitialAttribs.bFixedRotation;

	// Create the Rigid Body
	auto bodyResult = pPhysicsWorld->GetRef().CreateOwnedBody( bodyDef );
	if ( !bodyResult )
	{
		SCION_ERROR( "Failed to create the rigid body - {}", jade::b2d::ToString( bodyResult.error() ) );
		return;
	}

	m_pRigidBody = Scion::Physics::MakeSharedBody( std::move( *bodyResult ) );

	// Create the user data
	m_pUserData = MakeUserData( m_InitialAttribs.objectData );

	// Create the shape def
	auto shapeDef{ jade::b2d::ShapeDef::Default() };
	shapeDef.userData = m_pUserData.get();
	shapeDef.density = m_InitialAttribs.density;
	shapeDef.material.friction = m_InitialAttribs.friction;
	shapeDef.material.restitution = m_InitialAttribs.restitution;
	shapeDef.isSensor = m_InitialAttribs.bIsSensor;
	// Sensors only report shapes that have sensor events on, so every shape has them
	shapeDef.enableSensorEvents = true;
	shapeDef.enableContactEvents = true;
	shapeDef.enableHitEvents = true;

	if ( m_InitialAttribs.bUseFilters )
	{
		shapeDef.filter.categoryBits = m_InitialAttribs.filterCategory;
		shapeDef.filter.maskBits = m_InitialAttribs.filterMask;
		shapeDef.filter.groupIndex = m_InitialAttribs.groupIndex;
	}

	// Create the shape
	jade::b2d::Result<jade::b2d::ShapeRef> shapeResult{ std::unexpected{ jade::b2d::Error::InvalidGeometry } };

	std::vector<jade::b2d::Vec2> points{};
	points.reserve( m_InitialAttribs.points.size() );
	for ( const auto& point : m_InitialAttribs.points )
	{
		points.push_back( jade::b2d::Vec2{ point.x * m_InitialAttribs.scale.x * PIXELS_TO_METERS,
										   point.y * m_InitialAttribs.scale.y * PIXELS_TO_METERS } );
	}

	if ( m_InitialAttribs.bChain )
	{
		const std::size_t minPoints{ m_InitialAttribs.bChainLoop ? 3u : 2u };
		if ( points.size() < minPoints )
		{
			SCION_ERROR( "Failed to create the chain - not enough points." );
			return;
		}

		// Open chains need ghost points past both ends, extend the first and last edge
		const auto ghost1{ points.front() + ( points.front() - points[ 1 ] ) };
		const auto ghost2{ points.back() + ( points.back() - points[ points.size() - 2 ] ) };
		const jade::b2d::SurfaceMaterial material{ .friction = m_InitialAttribs.friction,
												   .restitution = m_InitialAttribs.restitution };

		jade::b2d::ChainDef chainDef{};
		chainDef.userData = m_pUserData.get();
		chainDef.points = points;
		chainDef.ghost1 = ghost1;
		chainDef.ghost2 = ghost2;
		chainDef.materials = std::span<const jade::b2d::SurfaceMaterial>{ &material, 1 };
		chainDef.filter = shapeDef.filter;
		chainDef.isLoop = m_InitialAttribs.bChainLoop;
		chainDef.enableSensorEvents = true;

		auto chainResult = m_pRigidBody->CreateChain( chainDef );
		if ( !chainResult )
		{
			SCION_ERROR( "Failed to create the chain - {}", jade::b2d::ToString( chainResult.error() ) );
			return;
		}

		// The first segment stands in for the chain when a single shape is needed
		const auto segments = chainResult->GetSegments();
		if ( !segments.empty() )
			m_Shape = segments.front();

		return;
	}

	if ( m_InitialAttribs.bCapsule )
	{
		const auto halfLength{ PIXELS_TO_METERS * m_InitialAttribs.capsuleHalfLength * m_InitialAttribs.scale.y };
		const jade::b2d::Capsule capsule{ .center1 = jade::b2d::Vec2{ 0.f, -halfLength },
										  .center2 = jade::b2d::Vec2{ 0.f, halfLength },
										  .radius =
											  PIXELS_TO_METERS * m_InitialAttribs.radius * m_InitialAttribs.scale.x };
		shapeResult = m_pRigidBody->CreateShape( shapeDef, capsule );
	}
	else if ( !points.empty() )
	{
		if ( auto polygon = jade::b2d::Polygon::FromPoints( points, PIXELS_TO_METERS * m_InitialAttribs.cornerRadius ) )
			shapeResult = m_pRigidBody->CreateShape( shapeDef, *polygon );
	}
	else if ( bCircle )
	{
		const jade::b2d::Circle circle{
			.center = {}, .radius = PIXELS_TO_METERS * m_InitialAttribs.radius * m_InitialAttribs.scale.x };
		shapeResult = m_pRigidBody->CreateShape( shapeDef, circle );
	}
	else if ( m_InitialAttribs.bBoxShape )
	{
		const auto halfWidth = PIXELS_TO_METERS * m_InitialAttribs.boxSize.x * m_InitialAttribs.scale.x * 0.5f;
		const auto halfHeight = PIXELS_TO_METERS * m_InitialAttribs.boxSize.y * m_InitialAttribs.scale.y * 0.5f;

		if ( halfWidth > 0.f && halfHeight > 0.f )
			shapeResult = m_pRigidBody->CreateShape( shapeDef, jade::b2d::Polygon::MakeBox( halfWidth, halfHeight ) );
	}
	else
	{
		// TODO: Add the ability to create various convex polygon shapes based on the number
		// of vertices and their position.
		// Currently hardcoded to a 4 vertice shape, square, rect, diamond, etc.
		auto halfWidth = PIXELS_TO_METERS * m_InitialAttribs.boxSize.x * m_InitialAttribs.scale.x * 0.5f;
		auto halfHeight = PIXELS_TO_METERS * m_InitialAttribs.boxSize.y * m_InitialAttribs.scale.y * 0.5f;

		const std::array<jade::b2d::Vec2, 4> vertices{ jade::b2d::Vec2{ 0.f, 0.f },
													   jade::b2d::Vec2{ halfWidth, -halfHeight },
													   jade::b2d::Vec2{ -halfWidth, -halfHeight },
													   jade::b2d::Vec2{ 0.f, -halfHeight * 2.f } };

		if ( auto polygon = jade::b2d::Polygon::FromPoints( vertices ) )
			shapeResult = m_pRigidBody->CreateShape( shapeDef, *polygon );
	}

	if ( !shapeResult )
	{
		SCION_ERROR( "Failed to create the rigid body shape! {}", jade::b2d::ToString( shapeResult.error() ) );
		return;
	}

	m_Shape = *shapeResult;
}

PhysicsComponent::PhysicsComponent()
	: PhysicsComponent( PhysicsAttributes{} )
{
}

const bool PhysicsComponent::IsSensor() const
{
	if ( !m_Shape.IsValid() )
		return false;

	return m_Shape.IsSensor();
}

Scion::Physics::ObjectData PhysicsComponent::CastRay( const jade::b2d::Vec2& point1,
													  const jade::b2d::Vec2& point2 ) const
{
	const auto body = GetBody();
	if ( !body.IsValid() )
	{
		return {};
	}

	RayCastCallback callback{};

	auto& coreGlobals = CORE_GLOBALS();
	const auto& M2P = coreGlobals.MetersToPixels();

	const auto& scaledWidth = coreGlobals.ScaledWidth();
	const auto& scaledHeight = coreGlobals.ScaledHeight();

	auto ax = ( point1.x / M2P ) - scaledWidth * 0.5f;
	auto ay = ( point1.y / M2P ) - scaledHeight * 0.5f;

	auto bx = ( point2.x / M2P ) - scaledWidth * 0.5f;
	auto by = ( point2.y / M2P ) - scaledHeight * 0.5f;

	callback.Cast( jade::b2d::WorldRef{ body.GetWorldId() }, jade::b2d::Vec2{ ax, ay }, jade::b2d::Vec2{ bx, by } );

	if ( callback.IsHit() )
	{
		if ( UserData* pData = callback.HitShape().GetUserData<UserData>() )
		{
			try
			{
				auto objectData = std::any_cast<ObjectData>( pData->userData );
				return objectData;
			}
			catch ( const std::bad_any_cast& ex )
			{
				SCION_ERROR( "Failed to cast to object data. Error: {}", ex.what() );
			}
		}
	}

	return Scion::Physics::ObjectData{};
}

std::vector<Scion::Physics::ObjectData> PhysicsComponent::BoxTrace( const jade::b2d::Vec2& lowerBounds,
																	const jade::b2d::Vec2& upperBounds ) const
{
	const auto body = GetBody();
	if ( !body.IsValid() )
	{
		return {};
	}

	std::vector<Scion::Physics::ObjectData> objectDataVec{};

	BoxTraceCallback callback{};

	auto& coreGlobals = CORE_GLOBALS();
	const auto& M2P = coreGlobals.MetersToPixels();

	const auto& scaledWidth = coreGlobals.ScaledWidth();
	const auto& scaledHeight = coreGlobals.ScaledHeight();

	jade::b2d::AABB aabb{};
	aabb.lower =
		jade::b2d::Vec2{ ( lowerBounds.x / M2P ) - scaledWidth * 0.5f, ( lowerBounds.y / M2P ) - scaledHeight * 0.5f };

	aabb.upper =
		jade::b2d::Vec2{ ( upperBounds.x / M2P ) - scaledWidth * 0.5f, ( upperBounds.y / M2P ) - scaledHeight * 0.5f };

	callback.Query( jade::b2d::WorldRef{ body.GetWorldId() }, aabb );

	const auto& hitShapes = callback.GetShapes();
	if ( hitShapes.empty() )
		return objectDataVec;

	for ( const auto& hitShape : hitShapes )
	{
		UserData* pData = hitShape.GetUserData<UserData>();
		if ( !pData )
			continue;

		try
		{
			auto objectData = std::any_cast<ObjectData>( pData->userData );
			objectDataVec.push_back( objectData );
		}
		catch ( const std::bad_any_cast& e )
		{
			SCION_ERROR( "Failed to cast to object data - " + std::string{ e.what() } );
		}
	}

	return objectDataVec;
}

Scion::Physics::ObjectData PhysicsComponent::GetCurrentObjectData()
{
	SCION_ASSERT( m_pRigidBody );

	if ( !m_pRigidBody || !m_pUserData )
	{
		return {};
	}

	try
	{
		auto objectData = std::any_cast<ObjectData>( m_pUserData->userData );
		return objectData;
	}
	catch ( const std::bad_any_cast& e )
	{
		SCION_ERROR( "Failed to cast to object data - {}", e.what() );
	}

	return {};
}

void PhysicsComponent::SetFilterCategory( uint16_t category )
{
	if ( !m_Shape.IsValid() )
	{
		m_InitialAttribs.filterCategory = category;
		return;
	}

	auto copyFilter = m_Shape.GetFilter();
	copyFilter.categoryBits = category;
	m_Shape.SetFilter( copyFilter );
	m_InitialAttribs.filterCategory = category;
}

void PhysicsComponent::SetFilterCategory()
{
	SetFilterCategory( m_InitialAttribs.filterCategory );
}

void PhysicsComponent::SetFilterMask( uint16_t mask )
{
	if ( !m_Shape.IsValid() )
	{
		m_InitialAttribs.filterMask = mask;
		return;
	}

	auto copyFilter = m_Shape.GetFilter();
	copyFilter.maskBits = mask;
	m_Shape.SetFilter( copyFilter );
	m_InitialAttribs.filterMask = mask;
}

void PhysicsComponent::SetFilterMask()
{
	SetFilterMask( m_InitialAttribs.filterMask );
}

void PhysicsComponent::SetGroupIndex( int16_t index )
{
	if ( !m_Shape.IsValid() )
	{
		m_InitialAttribs.groupIndex = index;
		return;
	}

	auto copyFilter = m_Shape.GetFilter();
	copyFilter.groupIndex = index;
	m_Shape.SetFilter( copyFilter );
	m_InitialAttribs.groupIndex = index;
}

void PhysicsComponent::SetGroupIndex()
{
	SetGroupIndex( m_InitialAttribs.groupIndex );
}

void PhysicsComponent::SetCurrentObjectData( const Scion::Physics::ObjectData& objectData )
{
	SCION_ASSERT( m_pRigidBody );
	if ( !m_pRigidBody )
	{
		return;
	}

	if ( !m_pUserData )
	{
		SCION_ERROR( "Failed to set object data - user data is null" );
		return;
	}

	// Assign in place, other objects keep pointers to this object data in their contact lists
	if ( auto* pObjectData = std::any_cast<ObjectData>( &m_pUserData->userData ) )
		*pObjectData = objectData;
	else
		m_pUserData->userData = objectData;
}

void PhysicsComponent::SetOnPreSolve( const sol::protected_function& func )
{
	if ( !m_pUserData )
	{
		SCION_ERROR( "Failed to set OnPreSolve - the physics component is not initialized." );
		return;
	}

	auto* pObjectData = std::any_cast<ObjectData>( &m_pUserData->userData );
	if ( !pObjectData )
	{
		SCION_ERROR( "Failed to set OnPreSolve - the user data is not object data." );
		return;
	}

	pObjectData->onPreSolve = func;

	if ( m_Shape.IsValid() )
		m_Shape.EnablePreSolveEvents( true );

	// Box2D 3.2 skips pre-solve for resting contacts that are recycled, so a callback that changes its answer needs
	// fresh contacts
	if ( const auto body = GetBody(); body.IsValid() )
		body.EnableContactRecycling( false );
}

void PhysicsComponent::SetOnPostSolve( const sol::protected_function& func )
{
	if ( !m_pUserData )
	{
		SCION_ERROR( "Failed to set OnPostSolve - the physics component is not initialized." );
		return;
	}

	auto* pObjectData = std::any_cast<ObjectData>( &m_pUserData->userData );
	if ( !pObjectData )
	{
		SCION_ERROR( "Failed to set OnPostSolve - the user data is not object data." );
		return;
	}

	pObjectData->onPostSolve = func;

	if ( auto* pWorld = Scion::Physics::GetWorldFromBody( GetBody() ) )
	{
		if ( auto* pContactListener = pWorld->GetContactListener() )
			pContactListener->WatchPostSolve( m_Shape );
	}
}

void PhysicsComponent::SetOnHit( const sol::protected_function& func )
{
	if ( !m_pUserData )
	{
		SCION_ERROR( "Failed to set OnHit - the physics component is not initialized." );
		return;
	}

	auto* pObjectData = std::any_cast<ObjectData>( &m_pUserData->userData );
	if ( !pObjectData )
	{
		SCION_ERROR( "Failed to set OnHit - the user data is not object data." );
		return;
	}

	pObjectData->onHit = func;

	if ( m_Shape.IsValid() )
		m_Shape.EnableHitEvents( true );
}

void PhysicsComponent::CreatePhysicsLuaBind( sol::state& lua, entt::registry& registry )
{
	lua.new_usertype<ContactImpulseInfo>( "ContactImpulseInfo",
										  "count",
										  &ContactImpulseInfo::count,
										  "normalImpulses",
										  &ContactImpulseInfo::normalImpulses,
										  "tangentImpulses",
										  &ContactImpulseInfo::tangentImpulses );

	lua.new_usertype<ObjectData>(
		"ObjectData",
		"type_id",
		entt::type_hash<ObjectData>::value,
		sol::call_constructor,
		sol::factories(
			[]( const std::string& tag,
				const std::string& group,
				bool bCollider,
				bool bTrigger,
				bool bFriendly,
				std::uint32_t entityID ) { return ObjectData{ tag, group, bCollider, bTrigger, bFriendly, entityID }; },
			[]( const sol::table& objectData ) {
				return ObjectData{ objectData[ "tag" ].get_or( std::string{} ),
								   objectData[ "group" ].get_or( std::string{} ),
								   objectData[ "bCollider" ].get_or( false ),
								   objectData[ "bTrigger" ].get_or( false ),
								   objectData[ "bIsFriendly" ].get_or( false ),
								   objectData[ "entityID" ].get_or( (std::uint32_t)entt::null ) };
			} ),
		"tag",
		&ObjectData::tag,
		"group",
		&ObjectData::group,
		"bCollider",
		&ObjectData::bCollider,
		"bTrigger",
		&ObjectData::bTrigger,
		"bIsFriendly",
		&ObjectData::bIsFriendly,
		"entityID",
		&ObjectData::entityID,
		"contactEntities", // This returns the vector directly. Use physics.contactEntites
		sol::readonly_property( []( ObjectData& objData ) { return objData.GetContactEntities(); } ),
		"to_string",
		&ObjectData::to_string );

	lua.new_enum<RigidBodyType>( "BodyType",
								 { { "Static", RigidBodyType::STATIC },
								   { "Kinematic", RigidBodyType::KINEMATIC },
								   { "Dynamic", RigidBodyType::DYNAMIC } } );

	lua.new_usertype<PhysicsAttributes>(
		"PhysicsAttributes",
		sol::call_constructor,
		sol::factories( [] { return PhysicsAttributes{}; },
						[]( const sol::table& physAttr ) {
							return PhysicsAttributes{
								.eType = physAttr[ "eType" ].get_or( RigidBodyType::STATIC ),
								.density = physAttr[ "density" ].get_or( 100.f ),
								.friction = physAttr[ "friction" ].get_or( 0.2f ),
								.restitution = physAttr[ "restitution" ].get_or( 0.2f ),
								.restitutionThreshold = physAttr[ "restitutionThreshold" ].get_or( 0.2f ),
								.radius = physAttr[ "radius" ].get_or( 0.f ),
								.gravityScale = physAttr[ "gravityScale" ].get_or( 1.f ),
								.position = glm::vec2{ physAttr[ "position" ][ "x" ].get_or( 0.f ),
													   physAttr[ "position" ][ "y" ].get_or( 0.f ) },
								.scale = glm::vec2{ physAttr[ "scale" ][ "x" ].get_or( 0.f ),
													physAttr[ "scale" ][ "y" ].get_or( 0.f ) },
								.boxSize = glm::vec2{ physAttr[ "boxSize" ][ "x" ].get_or( 0.f ),
													  physAttr[ "boxSize" ][ "y" ].get_or( 0.f ) },
								.offset = glm::vec2{ physAttr[ "offset" ][ "x" ].get_or( 0.f ),
													 physAttr[ "offset" ][ "y" ].get_or( 0.f ) },
								.bCircle = physAttr[ "bCircle" ].get_or( false ),
								.bBoxShape = physAttr[ "bBoxShape" ].get_or( true ),
								.bFixedRotation = physAttr[ "bFixedRotation" ].get_or( true ),
								.bIsSensor = physAttr[ "bIsSensor" ].get_or( false ),
								.filterCategory = physAttr[ "filterCategory" ].get_or( (uint16_t)0 ),
								.filterMask = physAttr[ "filterMask" ].get_or( (uint16_t)0 ),
								.objectData =
									ObjectData{ physAttr[ "objectData" ][ "tag" ].get_or( std::string{} ),
												physAttr[ "objectData" ][ "group" ].get_or( std::string{} ),
												physAttr[ "objectData" ][ "bCollider" ].get_or( false ),
												physAttr[ "objectData" ][ "bTrigger" ].get_or( false ),
												physAttr[ "objectData" ][ "bIsFriendly" ].get_or( false ),
												physAttr[ "objectData" ][ "entityID" ].get_or( (std::uint32_t)0 ) } };
						} ),
		"eType",
		&PhysicsAttributes::eType,
		"density",
		&PhysicsAttributes::density,
		"friction",
		&PhysicsAttributes::friction,
		"restitution",
		&PhysicsAttributes::restitution,
		"restitutionThreshold",
		&PhysicsAttributes::restitutionThreshold,
		"radius",
		&PhysicsAttributes::radius,
		"gravityScale",
		&PhysicsAttributes::gravityScale,
		"position",
		&PhysicsAttributes::position,
		"scale",
		&PhysicsAttributes::scale,
		"boxSize",
		&PhysicsAttributes::boxSize,
		"offset",
		&PhysicsAttributes::offset,
		"bCircle",
		&PhysicsAttributes::bCircle,
		"bBoxShape",
		&PhysicsAttributes::bBoxShape,
		"bFixedRotation",
		&PhysicsAttributes::bFixedRotation,
		"bIsSensor",
		&PhysicsAttributes::bIsSensor,
		"objectData",
		&PhysicsAttributes::objectData
		// TODO: Add in filters and other properties as needed
	);

	auto& pPhysicsWorld = registry.ctx().get<Scion::Physics::PhysicsWorld>();
	SCION_ASSERT( pPhysicsWorld && "Physics World was not setup properly." );

	if ( !pPhysicsWorld )
	{
		SCION_ERROR( "Failed to create Physics Component Lua bind. Physics World was not set properly." );
		return;
	}

	auto& coreGlobals = CORE_GLOBALS();

	lua.new_usertype<PhysicsComponent>(
		"PhysicsComp",
		"type_id",
		&entt::type_hash<PhysicsComponent>::value,
		sol::call_constructor,
		sol::factories( [ & ]( const PhysicsAttributes& attr ) {
			PhysicsComponent pc{ attr };
			pc.Init( pPhysicsWorld, coreGlobals.WindowWidth(), coreGlobals.WindowHeight() );
			return pc;
		} ),
		"linearImpulse",
		[]( PhysicsComponent& pc, const glm::vec2& impulse ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.ApplyLinearImpulse( jade::b2d::Vec2{ impulse.x, impulse.y }, body.GetPosition(), true );
		},
		"angularImpulse",
		[]( PhysicsComponent& pc, float impulse ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.ApplyAngularImpulse( impulse, true );
		},
		"setLinearVelocity",
		[]( PhysicsComponent& pc, const glm::vec2& velocity ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.SetLinearVelocity( jade::b2d::Vec2{ velocity.x, velocity.y } );
		},
		"getLinearVelocity",
		[]( PhysicsComponent& pc ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return glm::vec2{ 0.f };
			}
			const auto linearVelocity = body.GetLinearVelocity();
			return glm::vec2{ linearVelocity.x, linearVelocity.y };
		},
		"setAngularVelocity",
		[]( PhysicsComponent& pc, float angularVelocity ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.SetAngularVelocity( angularVelocity );
		},
		"getAngularVelocity",
		[]( PhysicsComponent& pc ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return 0.f;
			}

			return body.GetAngularVelocity();
		},
		"applyForceToCenter",
		[]( PhysicsComponent& pc, const glm::vec2& force ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.ApplyForceToCenter( jade::b2d::Vec2{ force.x, force.y }, true );
		},
		"setGravityScale",
		[]( PhysicsComponent& pc, float gravityScale ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.SetGravityScale( gravityScale );
		},
		"getGravityScale",
		[]( PhysicsComponent& pc ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return 0.f;
			}

			return body.GetGravityScale();
		},
		"setTransform",
		[]( PhysicsComponent& pc, const glm::vec2& position, sol::optional<float> angle ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			auto& engineData = CoreEngineData::GetInstance();
			const auto p2m = engineData.PixelsToMeters();

			const auto scaleHalfHeight = engineData.ScaledHeight() * 0.5f;
			const auto scaleHalfWidth = engineData.ScaledWidth() * 0.5f;

			auto bx = ( position.x * p2m ) - scaleHalfWidth;
			auto by = ( position.y * p2m ) - scaleHalfHeight;

			// The angle is optional, in radians, and keeps the current rotation when it is left out
			const auto rotation = angle ? jade::b2d::Rot::FromAngle( *angle ) : body.GetRotation();
			body.SetTransform( jade::b2d::Vec2{ bx, by }, rotation );
			body.SetAwake( true );
		},
		"getTransform",
		[]( PhysicsComponent& pc ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return glm::vec2{ 0 };
			}

			const auto transform = body.GetTransform();
			return glm::vec2{ transform.p.x, transform.p.y };
		},
		"setBodyType",
		[ & ]( PhysicsComponent& pc, RigidBodyType type ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}

			body.SetType( ToBodyType( type ) );
		},
		"setAsBullet",
		[ & ]( PhysicsComponent& pc, bool bullet ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return;
			}
			body.SetBullet( bullet );
		},
		"isBullet",
		[ & ]( PhysicsComponent& pc ) {
			auto body = pc.GetBody();
			if ( !body.IsValid() )
			{
				// TODO: Add Error
				return false;
			}
			return body.IsBullet();
		},
		"setFilterCategory",
		[]( PhysicsComponent& pc, sol::optional<int> category ) {
			if ( category )
				pc.SetFilterCategory( static_cast<uint16_t>( *category ) );
			else
				pc.SetFilterCategory();
		},
		"setFilterMask",
		[]( PhysicsComponent& pc, sol::optional<int> mask ) {
			if ( mask )
				pc.SetFilterMask( static_cast<uint16_t>( *mask ) );
			else
				pc.SetFilterMask();
		},
		"setGroupIndex",
		[]( PhysicsComponent& pc, sol::optional<int> index ) {
			if ( index )
				pc.SetGroupIndex( static_cast<int16_t>( *index ) );
			else
				pc.SetGroupIndex();
		},
		"castRay",
		[]( PhysicsComponent& pc, const glm::vec2& p1, const glm::vec2& p2, sol::this_state s ) {
			auto objectData = pc.CastRay( jade::b2d::Vec2{ p1.x, p1.y }, jade::b2d::Vec2{ p2.x, p2.y } );
			return objectData.entityID == entt::null ? sol::lua_nil_t{} : sol::make_object( s, objectData );
		},
		"boxTrace",
		[]( PhysicsComponent& pc, const glm::vec2& lowerBounds, const glm::vec2& upperBounds, sol::this_state s ) {
			auto vecObjectData = pc.BoxTrace( jade::b2d::Vec2{ lowerBounds.x, lowerBounds.y },
											  jade::b2d::Vec2{ upperBounds.x, upperBounds.y } );
			return vecObjectData.empty() ? sol::lua_nil_t{} : sol::make_object( s, vecObjectData );
		},
		"objectData",
		[]( PhysicsComponent& pc ) { return pc.GetCurrentObjectData(); },
		"setOnPreSolve",
		[]( PhysicsComponent& pc, sol::protected_function func ) {
			if ( !func.valid() )
			{
				SCION_WARN( "Failed to set OnPreSolve. Function is not valid." );
				return;
			}

			pc.SetOnPreSolve( func );
		},
		"setOnPostSolve",
		[]( PhysicsComponent& pc, sol::protected_function func ) {
			if ( !func.valid() )
			{
				SCION_WARN( "Failed to set OnPostSolve. Function is not valid." );
				return;
			}

			pc.SetOnPostSolve( func );
		},
		"setOnHit",
		[]( PhysicsComponent& pc, sol::protected_function func ) {
			if ( !func.valid() )
			{
				SCION_WARN( "Failed to set OnHit. Function is not valid." );
				return;
			}

			pc.SetOnHit( func );
		} );
}
} // namespace Scion::Core::ECS
