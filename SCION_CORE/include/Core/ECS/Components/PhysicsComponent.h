#pragma once
#include <Physics/Box2DWrappers.h>
#include <Physics/UserData.h>
#include <Physics/PhysicsUtilities.h>
#include <sol/sol.hpp>
#include <glm/glm.hpp>
#include <entt/entt.hpp>
#include <vector>

namespace Scion::Core::ECS
{

struct PhysicsAttributes
{
	Scion::Physics::RigidBodyType eType{ Scion::Physics::RigidBodyType::STATIC };
	/* The density of the body, usually in kg/m^2. */
	float density{ 1.f };
	/* The Coulomb (dry) friction coefficient, usually in the range [0,1]. */
	float friction{ 0.2f };
	/* The restitution (bounce) usually in the range [0,1]. */
	float restitution{ 0.2f };
	/* Restitution velocity threshold, usually in m/s.
	Collisions above this speed have restitution applied (will bounce).*/
	float restitutionThreshold{ 1.f };
	/* If a circle, the radius of the circle shape. */
	float radius{ 0.f };
	/* Scale the gravity applied to this body. Non-dimensional. */
	float gravityScale{ 1.f };
	/* The initial world position of the body. */
	glm::vec2 position{ 0.f };
	/* The amount to scale the body based on it's shapes size. */
	glm::vec2 scale{ 1.f };
	/* If a box, the width and height of the box shape. */
	glm::vec2 boxSize{ 0.f };
	/* X/Y offset of the collider based on the TL position of the owner. */
	glm::vec2 offset{ 0.f };
	/* If the entity is a circle, the circle collider is used in construction for the size. */
	bool bCircle{ false };
	/* If the entity is a box, the box collider is used in construction for the size. */
	bool bBoxShape{ true };
	/* Should the body be prevented from rotating? */
	bool bFixedRotation{ true };
	/* A sensor shape generates overlap events but never generates a collision response. */
	bool bIsSensor{ false };
	/* Treat this body as high speed object that performs continuous collision detection against dynamic and kinematic
	bodies, but not other bullet bodies.*/
	bool bIsBullet{ false };
	/* Do we want to actually use filters with this body? */
	bool bUseFilters{ false };
	/*
	 * Filters - This is used to filter collisions on shapes.
	 * It affects shape-vs-shape collision and shape-versus-query collision (such as b2World_CastRay).
	 * See https://box2d.org/documentation/group__shape.html#structb2_filter for more information.
	 */
	uint16_t filterCategory{ 0 };
	/* The collision mask bits. This states the categories that this shape would accept for collision. */
	uint16_t filterMask{ 0 };
	/* Collision groups allow a certain group of objects to never collide (negative) or always collide (positive).
	A group index of zero has no effect. Non-zero group filtering always wins against the mask bits. */
	int16_t groupIndex{ 0 };
	/* Capsule shape. The radius above is the cap radius, the half length is along local Y (pixels).
	Capsules, polygons and chains are placed by position + offset, which is the body origin (no half size shift). */
	bool bCapsule{ false };
	float capsuleHalfLength{ 0.f };
	/* Convex polygon (3 to 8 points) or chain points, in pixels relative to the body origin. */
	std::vector<glm::vec2> points{};
	/* Rounds the corners of a polygon (pixels). */
	float cornerRadius{ 0.f };
	/* Build a one sided chain from the points instead of a polygon. Chains need a static body. */
	bool bChain{ false };
	bool bChainLoop{ false };
	/* Body damping, unitless. */
	float linearDamping{ 0.f };
	float angularDamping{ 0.f };
	/* Initial body rotation in radians. */
	float angle{ 0.f };
	/* This is the user specified data for each body. */
	Scion::Physics::ObjectData objectData{};
};

class PhysicsComponent
{
  public:
	PhysicsComponent();
	PhysicsComponent( const PhysicsAttributes& physicsAttr );
	~PhysicsComponent() = default;

	void Init( Scion::Physics::PhysicsWorld& pPhysicsWorld, int windowWidth, int windowHeight );
	const bool IsSensor() const;
	Scion::Physics::ObjectData CastRay( const jade::b2d::Vec2& point1, const jade::b2d::Vec2& point2 ) const;
	std::vector<Scion::Physics::ObjectData> BoxTrace( const jade::b2d::Vec2& lowerBounds,
													  const jade::b2d::Vec2& upperBounds ) const;
	Scion::Physics::ObjectData GetCurrentObjectData();

	void SetFilterCategory( uint16_t category );
	void SetFilterCategory();
	void SetFilterMask( uint16_t mask );
	void SetFilterMask();
	void SetGroupIndex( int16_t index );
	void SetGroupIndex();
	void SetCurrentObjectData( const Scion::Physics::ObjectData& objectData );

	/*
	 * @brief Sets the Lua onPreSolve function on the live object data and turns on pre-solve events for the shape.
	 * The function may return false to disable the contact for that step.
	 */
	void SetOnPreSolve( const sol::protected_function& func );

	/*
	 * @brief Sets the Lua onPostSolve function on the live object data. It is called after each step for
	 * every touching contact. See Scion::Physics::ContactListener::WatchPostSolve.
	 */
	void SetOnPostSolve( const sol::protected_function& func );

	/*
	 * @brief Sets the Lua onHit function on the live object data. It is called for hits faster than the world
	 * hit threshold with (other, approachSpeed, point, normal). The point is in world meters.
	 */
	void SetOnHit( const sol::protected_function& func );

	bool UseFilters() const { return m_InitialAttribs.bUseFilters; }

	/* Returns a non-owning handle. Check IsValid() on it, it is empty before Init or after the body is gone. */
	inline jade::b2d::BodyRef GetBody() const
	{
		return m_pRigidBody ? jade::b2d::BodyRef{ m_pRigidBody->GetId() } : jade::b2d::BodyRef{};
	}

	inline jade::b2d::ShapeRef GetShape() const { return m_Shape; }
	inline Scion::Physics::UserData* GetUserData() { return m_pUserData.get(); }

	/* The attributes may have changed. we need to make a function that will refill the attributes */
	inline const PhysicsAttributes& GetAttributes() const { return m_InitialAttribs; }
	inline PhysicsAttributes& GetChangableAttributes() { return m_InitialAttribs; }

	static void CreatePhysicsLuaBind( sol::state& lua, entt::registry& registry );

  private:
	std::shared_ptr<Scion::Physics::UserData> m_pUserData;
	std::shared_ptr<jade::b2d::Body> m_pRigidBody;
	jade::b2d::ShapeRef m_Shape;
	PhysicsAttributes m_InitialAttribs;
};
} // namespace Scion::Core::ECS
