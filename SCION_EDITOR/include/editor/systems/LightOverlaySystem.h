#pragma once
#include <entt/entt.hpp>
#include <memory>

namespace Scion::Core::ECS
{
class Registry;
}

namespace Scion::Rendering
{
class Camera2D;
class ShapeRenderer;
} // namespace Scion::Rendering

namespace Scion::Editor
{
/*
 * @brief Draws where the selected light reaches: a ring for the radius, and for a spot light the inner and
 * outer cone lines. Drawn after the composite, so it is never lit. The numbers come from the same function
 * the light pass uses, so the overlay matches what is lit.
 */
class LightOverlaySystem
{
  public:
	LightOverlaySystem();
	~LightOverlaySystem();

	// Does nothing when the entity is not valid or has no light
	void Update( Scion::Core::ECS::Registry& registry, Scion::Rendering::Camera2D& camera, entt::entity selected );

  private:
	std::unique_ptr<Scion::Rendering::ShapeRenderer> m_pShapeRenderer;
};
} // namespace Scion::Editor
