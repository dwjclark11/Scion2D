#pragma once
#include "Core/Systems/LightCollector.h"
#include <Rendering/Buffers/LightTypes.h>

#include <cstddef>
#include <vector>

namespace Scion::Core::ECS
{
class Registry;
}

namespace Scion::Rendering
{
class Camera2D;
}

namespace Scion::Core::Systems
{
/*
 * @brief Finds the lights that matter for one frame. Lights that are off, black or outside the camera view
 * are skipped. When more than maxLights remain, the ones closest to the center of the view are kept.
 */
class LightingSystem
{
  public:
	// Replaces the content of lights. Returns how many lights were found before the Max Lights cut.
	std::size_t Collect( ECS::Registry& registry, const Scion::Rendering::Camera2D& camera, std::size_t maxLights,
						 std::vector<Scion::Rendering::LightInstance>& lights );

  private:
	std::vector<LightCollector::Candidate> m_Candidates;
};
} // namespace Scion::Core::Systems
