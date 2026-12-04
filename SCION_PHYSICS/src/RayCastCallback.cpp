#include "Physics/RayCastCallback.h"

namespace Scion::Physics
{
void RayCastCallback::Cast( jade::b2d::WorldRef world, const jade::b2d::Vec2& point1, const jade::b2d::Vec2& point2 )
{
	m_bHit = false;

	const jade::b2d::Vec2 translation{ point2 - point1 };
	if ( jade::b2d::LengthSquared( translation ) <= 0.f )
		return;

	const jade::b2d::QueryFilter filter{ .categoryBits = UINT64_MAX, .maskBits = UINT64_MAX };
	const auto result{ world.CastRayClosest( point1, translation, filter ) };
	if ( !result.hit )
		return;

	m_bHit = true;
	m_HitShape = jade::b2d::ShapeRef{ result.shapeId };
	m_Point = result.point;
	m_Normal = result.normal;
	m_Fraction = result.fraction;
}

} // namespace Scion::Physics
