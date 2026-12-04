#include "Physics/BoxTraceCallback.h"

namespace Scion::Physics
{
void BoxTraceCallback::Query( jade::b2d::WorldRef world, const jade::b2d::AABB& aabb )
{
	m_Shapes.clear();

	if ( !jade::b2d::IsValidAABB( aabb ) )
		return;

	const jade::b2d::QueryFilter filter{ .categoryBits = UINT64_MAX, .maskBits = UINT64_MAX };

	world.OverlapAABB( aabb, filter, [ this ]( jade::b2d::ShapeId shapeId ) {
		m_Shapes.emplace_back( shapeId );
		return true;
	} );
}
} // namespace Scion::Physics
