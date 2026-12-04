#pragma once
#include "Physics/World.h"
#include <jade/b2d/JadeBox2D.hpp>
#include <memory>

namespace Scion::Physics
{
using PhysicsWorld = std::unique_ptr<World>;

/*
 * BodyDestroyer
 * Custom deleter that allows us to wrap a jade::b2d::Body in a shared_ptr.
 * It releases the body's contacts first, then destroys the body.
 */
struct BodyDestroyer
{
	void operator()( jade::b2d::Body* pBody ) const;
};

/*
 * @brief Moves a jade::b2d::Body into an std::shared_ptr with a custom deleter.
 * @param Takes in the body to move. The caller's body is left empty.
 * @return Returns an std::shared_ptr that owns the body.
 */
inline std::shared_ptr<jade::b2d::Body> MakeSharedBody( jade::b2d::Body&& body )
{
	return std::shared_ptr<jade::b2d::Body>( new jade::b2d::Body{ std::move( body ) }, BodyDestroyer{} );
}
} // namespace Scion::Physics
