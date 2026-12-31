#pragma once

#include "LightLimits.h"
#include <glm/glm.hpp>
#include <string>

namespace sol
{
class state;
}

namespace Scion::Core::ECS
{
struct LightComponent
{
	ELightType eType{ ELightType::Point };
	/* RGB, each channel 0 to 1. */
	glm::vec3 color{ 1.f };
	float intensity{ LightLimits::DEFAULT_INTENSITY };
	/* Reach of the light in world units. */
	float radius{ LightLimits::DEFAULT_RADIUS };
	float falloff{ LightLimits::DEFAULT_FALLOFF };
	/* Offset from the owner position, multiplied by the transform scale. */
	glm::vec2 offset{ 0.f };
	float height{ 0.f };
	/* Spot only. Degrees. */
	float direction{ 0.f };
	float innerAngle{ LightLimits::DEFAULT_INNER_ANGLE };
	float outerAngle{ LightLimits::DEFAULT_OUTER_ANGLE };
	bool bEnabled{ true };
	/* Stored only. Nothing reads it yet. */
	bool bCastsShadows{ false };

	/* True when every value is in range. */
	[[nodiscard]] bool IsValid() const;

	/**
	 * @brief Puts every value into range. Non finite values go back to the default.
	 * @return true when something had to change.
	 */
	bool Sanitize();

	[[nodiscard]] std::string to_string() const;

	static void CreateLuaLightBind( sol::state& lua );
};
} // namespace Scion::Core::ECS
