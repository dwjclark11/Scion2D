#pragma once

#include <jade/b2d/JadeBox2D.hpp>
#include <vector>

namespace Scion::Physics
{
/*
 * BoxTraceCallback
 * Collects every shape whose bounds overlap an AABB. Filters are ignored, like the Box2D 2.4 query.
 * Must not be used during a world step.
 */
class BoxTraceCallback
{
  public:
	BoxTraceCallback() = default;

	/*
	 * @brief Finds the shapes overlapping the box. An invalid box finds nothing.
	 */
	void Query( jade::b2d::WorldRef world, const jade::b2d::AABB& aabb );
	std::vector<jade::b2d::ShapeRef>& GetShapes() { return m_Shapes; }

  private:
	std::vector<jade::b2d::ShapeRef> m_Shapes;
};
} // namespace Scion::Physics
