#pragma once
#include <glm/glm.hpp>
#include <cstddef>
#include <type_traits>

namespace Scion::Rendering
{
// One light as it goes to the GPU. Three vec4 values read as per instance vertex attributes.
// The layout is written again in the GLSL of the light shader.
struct LightInstance
{
	// xy = world position, z = radius, w = falloff
	glm::vec4 positionRadiusFalloff;
	// rgb = color multiplied by intensity, w = 0 for a point light and 1 for a spot light
	glm::vec4 colorType;
	// x = direction in radians, y = cos of the inner half angle, z = cos of the outer half angle, w = height
	glm::vec4 spot;
};

static_assert( sizeof( LightInstance ) == 48, "LightInstance must stay 48 bytes" );
static_assert( offsetof( LightInstance, positionRadiusFalloff ) == 0, "LightInstance::positionRadiusFalloff offset" );
static_assert( offsetof( LightInstance, colorType ) == 16, "LightInstance::colorType offset" );
static_assert( offsetof( LightInstance, spot ) == 32, "LightInstance::spot offset" );
static_assert( std::is_trivially_copyable_v<LightInstance>, "LightInstance is copied to the GPU as bytes" );

constexpr float LIGHT_TYPE_POINT = 0.f;
constexpr float LIGHT_TYPE_SPOT = 1.f;
} // namespace Scion::Rendering
