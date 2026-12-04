#pragma once
#include <jade/b2d/JadeBox2D.hpp>

namespace Scion::Physics
{
/*
 * RayCastCallback
 * Casts a ray and keeps the closest hit. Filters are ignored, like the Box2D 2.4 ray cast.
 * Must not be used during a world step.
 */
class RayCastCallback
{
  public:
	RayCastCallback() = default;

	/*
	 * @brief Casts a ray from point1 to point2 and stores the closest hit, if there is one.
	 */
	void Cast( jade::b2d::WorldRef world, const jade::b2d::Vec2& point1, const jade::b2d::Vec2& point2 );

	inline const bool IsHit() const { return m_bHit; }
	inline jade::b2d::ShapeRef HitShape() const { return m_HitShape; }
	inline const jade::b2d::Vec2 HitPoint() const { return m_Point; }
	inline const jade::b2d::Vec2 HitNormal() const { return m_Normal; }
	inline const float HitFraction() const { return m_Fraction; }

  private:
	jade::b2d::ShapeRef m_HitShape{};
	jade::b2d::Vec2 m_Point{};
	jade::b2d::Vec2 m_Normal{};
	float m_Fraction{ 0.f };
	bool m_bHit{ false };
};
} // namespace Scion::Physics
