#pragma once
#include <sol/sol.hpp>
#include <entt/entt.hpp>

namespace Scion::Core::Scripting
{
/*
 * PhysicsWorldBinder
 * Lua bindings for the parts of JadeBox2D that are not tied to one PhysicsComp:
 *  - Physics: world settings, counters, queries, explosions and unit conversion.
 *  - Joints: creates all nine joint types and returns a Joint handle.
 *  - CharacterMover: a kinematic capsule controller that slides along the world shapes.
 * It also adds the extra PhysicsAttributes fields and PhysicsComp methods.
 *
 * Positions and lengths are in pixels. Velocities, forces and impulses are in the Box2D units (meters).
 * Angles are in radians. None of the functions that change or query the world may be called from a
 * pre-solve callback, because that runs inside the step.
 */
class PhysicsWorldBinder
{
  public:
	static void CreateLuaPhysicsWorldBind( sol::state& lua, entt::registry& registry );
};
} // namespace Scion::Core::Scripting
